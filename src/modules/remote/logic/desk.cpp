#include "modules/remote/logic/desk.h"

#include <algorithm>
#include <map>

#include "modules/remote/logic/node_text.h"
#include "modules/remote/logic/token.h"
#include "modules/remote/platform/system.h"

namespace gubbins::remote {

namespace {

using Clock = std::chrono::steady_clock;

std::int64_t milliseconds_since(Clock::time_point then) {
	return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - then).count();
}

} // namespace

Answer Work::not_begun(std::int64_t silent_ms) const {
	return Answer::refusal(code::NOT_ANSWERING,
			"The game's main thread has not answered for " + std::to_string(silent_ms / 1000) +
					" seconds. Read the logs, then ask again or stop the game.");
}

/// The desk's end on its own thread.
class Desk::Worker : public SocketEvents {
public:
	explicit Worker(Desk &desk) : desk_(desk) {
		if (!desk_.options_.starter.empty()) {
			lonely_ = Lonely::WAITS;
			lonely_until_ = Clock::now() + std::chrono::milliseconds(desk_.options_.starter_first_ms);
		}
	}

	void run() {
		while (!desk_.stops_.load(std::memory_order_acquire)) {
			desk_.options_.socket->wait(wait_ms(), *this);
			answer_done();
			take_back_late();
			close_strangers();
			end_if_lonely();
		}
	}

	void on_open(ConnectionId connection) override {
		connections_.emplace(connection, Connection{ MessageReader(LOCKED_LIMITS), Clock::now() + std::chrono::milliseconds(desk_.options_.token_ms) });
	}

	void on_bytes(ConnectionId id, std::string_view bytes) override {
		const auto found = connections_.find(id);
		if (found == connections_.end()) {
			return;
		}
		Connection &connection = found->second;
		connection.reader.add(bytes);
		while (!connection.closes) {
			switch (connection.reader.next()) {
				case ReadState::NEEDS_MORE:
					return;
				case ReadState::READY:
					take(id, connection);
					break;
				case ReadState::WRONG_VERSION:
					refuse_and_close(id, connection, 0,
							Answer::refusal(code::VERSION_DIFFERS,
									"The pitwall program and the addon in the game are different versions. Ask the user to install the same version of both."));
					break;
				case ReadState::TOO_LARGE:
					refuse_and_close(id, connection, 0, Answer::refusal(code::TOO_LONG, "The message is too large."));
					break;
			}
		}
	}

	void on_closed(ConnectionId id) override {
		const auto closed = connections_.find(id);
		const bool was_starter = closed != connections_.end() && closed->second.is_starter;
		const std::string client = closed != connections_.end() && closed->second.is_known ? closed->second.client : std::string();
		connections_.erase(id);
		if (!client.empty() && desk_.options_.on_client_gone &&
				std::none_of(connections_.begin(), connections_.end(), [&client](const auto &one) { return one.second.client == client; })) {
			desk_.options_.on_client_gone(client);
		}
		if (was_starter && lonely_ == Lonely::NOT &&
				std::none_of(connections_.begin(), connections_.end(), [](const auto &one) { return one.second.is_starter; })) {
			lonely_ = Lonely::WAITS;
			lonely_until_ = Clock::now() + std::chrono::milliseconds(desk_.options_.starter_back_ms);
		}
		std::erase_if(jobs_, [&](const std::shared_ptr<Job> &job) {
			if (job->connection != id) {
				return false;
			}
			// Nothing happens late for a client that is gone.
			job->dropped.store(true, std::memory_order_release);
			take_back(*job);
			return true;
		});
	}

private:
	struct Connection {
		MessageReader reader;
		/// When it must have given its token.
		Clock::time_point token_by;
		bool is_known = false;
		/// It belongs to the program that started the game.
		bool is_starter = false;
		Rights rights{};
		int wrong_tokens = 0;
		bool closes = false;
		/// The name that its program gave.
		std::string client{};
	};

	/// A game that a program started, without a connection of that program.
	enum class Lonely : std::uint8_t {
		NOT,
		WAITS, ///< For the program, until `lonely_until_`.
		ENDS, ///< The main thread was asked to end the game, and has until `lonely_until_`.
		GONE, ///< The process was ended.
	};

	/// The time to the next thing that no message brings, or -1.
	std::int64_t wait_ms() const {
		Clock::time_point next = Clock::time_point::max();
		for (const std::shared_ptr<Job> &job : jobs_) {
			if (job->state.load(std::memory_order_acquire) == Job::State::WAITING) {
				next = std::min(next, job->begin_by);
			}
		}
		for (const auto &[id, connection] : connections_) {
			if (!connection.is_known && !connection.closes) {
				next = std::min(next, connection.token_by);
			}
		}
		if (lonely_ == Lonely::WAITS || lonely_ == Lonely::ENDS) {
			next = std::min(next, lonely_until_);
		}
		if (next == Clock::time_point::max()) {
			return -1;
		}
		return std::max<std::int64_t>(0, std::chrono::ceil<std::chrono::milliseconds>(next - Clock::now()).count());
	}

	void take(ConnectionId id, Connection &connection) {
		const JsonDocument document = read_json(connection.reader.json());
		const JsonObject request(yyjson_doc_get_root(document.get()));
		const std::int64_t number = request.number("id").value_or(0);
		const std::string_view name = request.text("call").value_or(std::string_view());
		if (!connection.is_known) {
			greet(id, connection, number, name == "hello" ? request : JsonObject());
			return;
		}
		const std::vector<Call> &calls = desk_.options_.calls;
		const auto call = std::find_if(calls.begin(), calls.end(), [name](const Call &one) { return one.name == name; });
		if (!request.is_there()) {
			reply(id, number, Answer::refusal(code::BAD_VALUE, "The request is not a JSON object."));
		} else if (call == calls.end()) {
			reply(id, number, Answer::refusal(code::NOT_FOUND, "The game does not know this request."));
		} else if (call->needs != nullptr && !(connection.rights.*call->needs)) {
			reply(id, number, Answer::refusal(code::NOT_ALLOWED, call->needs == &Rights::change ? "The user did not allow changes of a running game. They must start this server with --allow-change." : "The user did not allow pictures. They must start this server with --allow-picture."));
		} else if (call->now) {
			reply(id, number, call->now(request.object("arguments")));
		} else if (jobs_.size() == MOST_REQUESTS) {
			reply(id, number, Answer::refusal(code::BUSY, "Too many requests wait for the game. Ask again later."));
		} else {
			begin(id, number, *call, request.object("arguments"));
		}
	}

	void greet(ConnectionId id, Connection &connection, std::int64_t number, const JsonObject &hello) {
		if (token_matches(desk_.options_.token, hello.text("token").value_or(""))) {
			connection.is_known = true;
			connection.rights = { hello.flag("allow_picture").value_or(false), hello.flag("allow_change").value_or(false) };
			connection.client = std::string(hello.text("client").value_or(""));
			if (token_matches(desk_.options_.starter, hello.text("starter").value_or(""))) {
				connection.is_starter = true;
				// A main thread that was asked to end the game may be on its way already.
				lonely_ = lonely_ == Lonely::WAITS ? Lonely::NOT : lonely_;
			}
			connection.reader.set_limits(OPEN_LIMITS);
			reply(id, number, desk_.options_.greeting);
			return;
		}
		Answer refusal = Answer::refusal(code::NOT_ALLOWED, "The token is not that of this game.");
		if (++connection.wrong_tokens == MOST_WRONG_TOKENS) {
			refuse_and_close(id, connection, number, std::move(refusal));
		} else {
			reply(id, number, std::move(refusal));
		}
	}

	void begin(ConnectionId id, std::int64_t number, const Call &call, const JsonObject &arguments) {
		Answer refusal;
		std::unique_ptr<Work> work = call.work(arguments, refusal);
		if (work == nullptr) {
			reply(id, number, std::move(refusal));
			return;
		}
		auto job = std::make_shared<Job>();
		job->connection = id;
		job->request = number;
		job->work = std::move(work);
		job->call = &call;
		const Clock::time_point now = Clock::now();
		job->begin_by = now + std::chrono::milliseconds(desk_.options_.begin_ms);
		// An idle link asks nothing of the main thread, so that time is no silence.
		if (desk_.served_.load(std::memory_order_acquire) >= silent_since_) {
			silent_since_ = now;
		}
		jobs_.push_back(job);
		bool asks = false;
		{
			const std::lock_guard lock(desk_.mutex_);
			desk_.asked_.push_back(std::move(job));
			asks = !std::exchange(desk_.main_asked_, true);
		}
		if (asks) {
			desk_.options_.ask_main();
		}
	}

	void answer_done() {
		Jobs done;
		{
			const std::lock_guard lock(desk_.mutex_);
			done.swap(desk_.done_);
		}
		for (const std::shared_ptr<Job> &job : done) {
			if (std::erase(jobs_, job) > 0) {
				Answer answer = job->work->answer();
				if (job->call->acts && answer.code.empty()) {
					last_action_ = { job->call->name, connections_.at(job->connection).client, Clock::now() };
				}
				reply(job->connection, job->request, std::move(answer), job->main_usec);
			}
		}
	}

	/// Whether the main thread had not begun the job, and now never will.
	bool take_back(Job &job) {
		Job::State waiting = Job::State::WAITING;
		if (!job.state.compare_exchange_strong(waiting, Job::State::TAKEN_BACK, std::memory_order_acq_rel)) {
			return false;
		}
		// A main thread that hangs never empties the list itself.
		const std::lock_guard lock(desk_.mutex_);
		std::erase_if(desk_.asked_, [&job](const std::shared_ptr<Job> &one) { return one.get() == &job; });
		return true;
	}

	void take_back_late() {
		const Clock::time_point now = Clock::now();
		std::erase_if(jobs_, [&](const std::shared_ptr<Job> &job) {
			if (now < job->begin_by || !take_back(*job)) {
				return false;
			}
			reply(job->connection, job->request, job->work->not_begun(milliseconds_since(silent_since_)));
			return true;
		});
	}

	void close_strangers() {
		const Clock::time_point now = Clock::now();
		for (auto &[id, connection] : connections_) {
			if (!connection.is_known && !connection.closes && now >= connection.token_by) {
				refuse_and_close(id, connection, 0, Answer::refusal(code::NOT_ALLOWED, "No token came in time."));
			}
		}
	}

	void end_if_lonely() {
		const Clock::time_point now = Clock::now();
		if (lonely_ == Lonely::WAITS && now >= lonely_until_) {
			lonely_ = Lonely::ENDS;
			lonely_until_ = now + std::chrono::milliseconds(desk_.options_.end_ms);
			desk_.options_.ask_end();
		} else if (lonely_ == Lonely::ENDS && now >= lonely_until_) {
			lonely_ = Lonely::GONE;
			desk_.options_.force_end();
		}
	}

	void refuse_and_close(ConnectionId id, Connection &connection, std::int64_t number, Answer refusal) {
		connection.closes = true;
		reply(id, number, std::move(refusal));
		desk_.options_.socket->close(id);
	}

	/// The only way out: each text of the game passes the redactor here.
	void reply(ConnectionId id, std::int64_t number, Answer answer, std::int64_t main_usec = 0) {
		auto redacted = static_cast<std::size_t>(answer.redacted);
		const auto clean = [&](std::string &text, std::size_t unsure_bytes = 0) {
			logic::Redaction redaction = desk_.options_.redactor.redact(text, unsure_bytes);
			redacted += redaction.total();
			text = std::move(redaction.text);
		};
		if (answer.messages.ends.empty()) {
			clean(answer.text);
		} else {
			logic::Redaction redaction = desk_.options_.redactor.redact_each(answer.messages);
			redacted += redaction.total();
			answer.text = std::move(redaction.text);
		}
		if (!answer.long_text.ends.empty()) {
			std::string finished;
			answer.long_text.for_each([&](std::string_view entry) { finished += finish_strings(entry, clean); });
			answer.block = std::move(finished);
		}
		JsonDraft draft;
		yyjson_mut_val *root = start_object(draft);
		yyjson_mut_obj_add_int(draft.get(), root, "id", number);
		yyjson_mut_obj_add_bool(draft.get(), root, "ok", answer.code.empty());
		if (!answer.code.empty()) {
			add_text(draft, root, "code", answer.code);
		}
		add_text(draft, root, "text", answer.text);
		yyjson_mut_val *fields = yyjson_mut_obj_add_obj(draft.get(), root, "fields");
		for (auto &[name, value] : answer.fields) {
			if (auto *text = std::get_if<std::string>(&value)) {
				clean(*text);
				add_text(draft, fields, name, *text);
			} else if (const auto *whole = std::get_if<std::int64_t>(&value)) {
				yyjson_mut_obj_add_int(draft.get(), fields, name, *whole);
			} else {
				yyjson_mut_obj_add_bool(draft.get(), fields, name, std::get<bool>(value));
			}
		}
		yyjson_mut_obj_add_int(draft.get(), root, "main_us", main_usec);
		yyjson_mut_obj_add_uint(draft.get(), root, "redacted", redacted);
		const auto asker = connections_.find(id);
		const std::int64_t acted_ms = milliseconds_since(last_action_.when);
		if (!last_action_.name.empty() && acted_ms < TOLD_MS && asker != connections_.end() && asker->second.client != last_action_.client) {
			add_text(draft, root, "other_action", last_action_.name);
			yyjson_mut_obj_add_int(draft.get(), root, "other_action_ms", acted_ms);
		}
		std::string message;
		if (append_message(message, written(draft), answer.block)) {
			desk_.options_.socket->send(id, std::move(message));
		} else {
			reply(id, number, Answer::refusal(code::TOO_LONG, "The answer is too large. Ask for less at a time."), main_usec);
		}
	}

	Desk &desk_;
	std::map<ConnectionId, Connection> connections_;
	/// Each request that waits for its answer.
	std::vector<std::shared_ptr<Job>> jobs_;
	/// The last call that changed what the game does.
	struct Action {
		std::string name;
		std::string client;
		Clock::time_point when;
	};
	Action last_action_;
	Lonely lonely_ = Lonely::NOT;
	Clock::time_point lonely_until_;
	/// When the main thread was asked for the first time since it last served the desk.
	Clock::time_point silent_since_ = Clock::time_point::min();
};

Desk::Desk(Options options) : options_(std::move(options)), served_(Clock::now()) {
	thread_ = std::thread([this] {
		name_this_thread("gubbins-remote");
		Worker(*this).run();
	});
}

Desk::~Desk() {
	stops_.store(true, std::memory_order_release);
	options_.socket->wake();
	thread_.join();
}

bool Desk::serve() {
	// A step can run a script of the game, which can let the engine call this again.
	if (is_serving_) {
		return true;
	}
	is_serving_ = true;
	{
		const std::lock_guard lock(mutex_);
		serving_.insert(serving_.end(), asked_.begin(), asked_.end());
		asked_.clear();
	}
	Jobs later;
	const Clock::time_point began = Clock::now();
	Clock::time_point now = began;
	// The next step may take as long as the longest one so far.
	Clock::duration longest = Clock::duration::zero();
	while (!serving_.empty() && now - began + longest < std::chrono::microseconds(SLICE_USEC)) {
		const std::shared_ptr<Job> job = std::move(serving_.front());
		serving_.pop_front();
		Job::State waiting = Job::State::WAITING;
		job->state.compare_exchange_strong(waiting, Job::State::BEGUN, std::memory_order_acq_rel);
		if (job->state.load(std::memory_order_acquire) != Job::State::BEGUN || job->dropped.load(std::memory_order_acquire)) {
			continue;
		}
		const Work::Progress progress = job->work->step();
		const Clock::time_point after = Clock::now();
		longest = std::max(longest, after - now);
		job->main_usec += std::chrono::duration_cast<std::chrono::microseconds>(after - now).count();
		now = after;
		if (progress != Work::Progress::DONE) {
			(progress == Work::Progress::GOES_ON ? serving_ : later).push_back(job);
			continue;
		}
		{
			const std::lock_guard lock(mutex_);
			done_.push_back(job);
		}
		options_.socket->wake();
	}
	serving_.insert(serving_.end(), later.begin(), later.end());
	served_.store(now, std::memory_order_release);
	is_serving_ = false;
	const std::lock_guard lock(mutex_);
	main_asked_ = !serving_.empty() || !asked_.empty();
	return main_asked_;
}

} // namespace gubbins::remote
