#include "modules/remote/logic/desk.h"

#include <algorithm>
#include <map>
#include <numeric>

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
	explicit Worker(Desk &desk) : desk_(desk) {}

	void run() {
		while (!desk_.stops_.load(std::memory_order_acquire)) {
			desk_.options_.socket->wait(wait_ms(), *this);
			answer_done();
			take_back_late();
			close_strangers();
		}
	}

	void on_open(ConnectionId connection) override {
		connections_.emplace(connection, Connection{ MessageReader(LOCKED_LIMITS), false, 0,
				Clock::now() + std::chrono::milliseconds(desk_.options_.token_ms) });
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
									"The game and the program speak different versions of the link. Install the same version of both."));
					break;
				case ReadState::TOO_LARGE:
					refuse_and_close(id, connection, 0, Answer::refusal(code::TOO_LONG, "The message is too large."));
					break;
			}
		}
	}

	void on_closed(ConnectionId id) override {
		connections_.erase(id);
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
		bool is_known = false;
		int wrong_tokens = 0;
		/// When it must have given its token.
		Clock::time_point token_by;
		bool closes = false;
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
			greet(id, connection, number, name == "hello" ? request.text("token").value_or(std::string_view()) : "");
			return;
		}
		const std::vector<Call> &calls = desk_.options_.calls;
		const auto call = std::find_if(calls.begin(), calls.end(), [name](const Call &one) { return one.name == name; });
		if (!request.is_there()) {
			reply(id, number, Answer::refusal(code::BAD_VALUE, "The request is not a JSON object."));
		} else if (call == calls.end()) {
			reply(id, number, Answer::refusal(code::NOT_FOUND, "The game does not know this request."));
		} else if (call->now) {
			reply(id, number, call->now(request.object("arguments")));
		} else if (jobs_.size() == MOST_REQUESTS) {
			reply(id, number, Answer::refusal(code::BUSY, "Too many requests wait for the game. Ask again later."));
		} else {
			begin(id, number, *call, request.object("arguments"));
		}
	}

	void greet(ConnectionId id, Connection &connection, std::int64_t number, std::string_view token) {
		if (token_matches(desk_.options_.token, token)) {
			connection.is_known = true;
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
				reply(job->connection, job->request, job->work->answer(), job->main_usec);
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

	void refuse_and_close(ConnectionId id, Connection &connection, std::int64_t number, Answer refusal) {
		connection.closes = true;
		reply(id, number, std::move(refusal));
		desk_.options_.socket->close(id);
	}

	/// The only way out: each text of the game passes the redactor here.
	void reply(ConnectionId id, std::int64_t number, Answer answer, std::int64_t main_usec = 0) {
		std::size_t redacted = 0;
		const auto clean = [&](std::string &text) {
			logic::Redaction redaction = desk_.options_.redactor.redact(text);
			redacted += std::accumulate(redaction.counts.begin(), redaction.counts.end(), std::size_t{ 0 });
			text = std::move(redaction.text);
		};
		clean(answer.text);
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
	const Clock::time_point began = Clock::now();
	Clock::time_point now = began;
	while (!serving_.empty() && now - began < std::chrono::microseconds(SLICE_USEC)) {
		const std::shared_ptr<Job> job = std::move(serving_.front());
		serving_.pop_front();
		Job::State waiting = Job::State::WAITING;
		job->state.compare_exchange_strong(waiting, Job::State::BEGUN, std::memory_order_acq_rel);
		if (job->state.load(std::memory_order_acquire) != Job::State::BEGUN || job->dropped.load(std::memory_order_acquire)) {
			continue;
		}
		const bool is_done = job->work->step();
		const Clock::time_point after = Clock::now();
		job->main_usec += std::chrono::duration_cast<std::chrono::microseconds>(after - now).count();
		now = after;
		if (!is_done) {
			serving_.push_back(job);
			continue;
		}
		{
			const std::lock_guard lock(mutex_);
			done_.push_back(job);
		}
		options_.socket->wake();
	}
	served_.store(now, std::memory_order_release);
	is_serving_ = false;
	const std::lock_guard lock(mutex_);
	main_asked_ = !serving_.empty() || !asked_.empty();
	return main_asked_;
}

} // namespace gubbins::remote
