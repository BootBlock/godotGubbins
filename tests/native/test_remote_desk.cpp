// Pins the desk: the game's end of the link, over a real socket, with this test as the main thread. The regressions each
// catches: an answer for a client without the token; a client that may guess for ever, or stay with no token; a request
// that hangs with the main thread; one that was taken back, or whose client left, and still happens later; a request too
// many that is served; a long work that keeps the others or the frame waiting; a reply that skips the redactor; a
// reply too large that never comes; a main thread that is asked more than once for the same work.
#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "modules/remote/logic/desk.h"
#include "remote_support.h"

using namespace gubbins::remote;

namespace {

const std::string TOKEN(64, 'a');

/// A limit that a test waits out, and that a busy machine still meets where the test must be inside it.
constexpr std::int64_t PATIENT_MS = 1'000;

/// A client that speaks the message form.
class Client {
public:
	explicit Client(const std::string &address) : socket_(LocalClient::connect(address, HUNG_MS)) {}

	bool send(const std::string &json) {
		std::string message;
		return append_message(message, json) && socket_->send(message, HUNG_MS);
	}
	/// The JSON of the next reply, or empty once the connection ended.
	std::string next() {
		for (;;) {
			if (reader_.next() == ReadState::READY) {
				return std::string(reader_.json());
			}
			std::string bytes;
			const LocalClient::Received received = socket_->receive(bytes, HUNG_MS);
			if (received != LocalClient::Received::BYTES) {
				has_ended_ = received == LocalClient::Received::CLOSED;
				return {};
			}
			reader_.add(bytes);
		}
	}
	/// Whether the game ends the connection, with no reply before.
	bool ends() { return next().empty() && has_ended_; }
	std::string ask(const std::string &json) { return send(json) ? next() : std::string(); }
	bool greet(const std::string &name = {}, const std::string &starter = {}) {
		return ask(R"({"id":1,"call":"hello","token":")" + TOKEN + R"(","client":")" + name + R"(","starter":")" + starter + "\"}").find(R"("ok":true)") !=
				std::string::npos;
	}

private:
	std::unique_ptr<LocalClient> socket_;
	MessageReader reader_{ OPEN_LIMITS };
	bool has_ended_ = false;
};

bool has(const std::string &text, const std::string &part) {
	return text.find(part) != std::string::npos;
}

/// The number after `name` in a reply, or -1.
std::int64_t number_after(const std::string &text, const std::string &name) {
	const std::size_t at = text.find(name);
	return at == std::string::npos ? -1 : std::stoll(text.substr(at + name.size()));
}

/// A work of `steps` steps, each of `step_us`, that counts what it did.
struct Steps : Work {
	Steps(std::atomic<int> &counter, std::int64_t steps, std::int64_t each_us, Progress between_steps = Progress::GOES_ON) :
			done(counter), left(steps), step_us(each_us), between(between_steps) {}
	Progress step() override {
		const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(step_us);
		if (step_us >= 1'000) {
			std::this_thread::sleep_until(until);
		}
		// A sleep is too long for a short step.
		while (std::chrono::steady_clock::now() < until) {
		}
		++done;
		return --left == 0 ? Progress::DONE : between;
	}
	Answer answer() override { return { {}, "worked", {}, {} }; }
	Answer not_begun(std::int64_t silent_ms) const override {
		Answer answer = Work::not_begun(silent_ms);
		answer.fields = { { "silent_ms", silent_ms } };
		return answer;
	}
	std::atomic<int> &done;
	std::int64_t left;
	std::int64_t step_us;
	Progress between;
};

/// A desk at an address of its own, whose main thread is the test's.
struct Game {
	explicit Game(std::int64_t begin_ms = HUNG_MS, std::int64_t token_ms = HUNG_MS, std::string starter = {}, std::int64_t starter_ms = HUNG_MS) {
		Desk::Options options;
		std::string problem;
		options.socket = LocalSocket::listen(address, problem);
		REQUIRE_MESSAGE(options.socket != nullptr, problem);
		options.token = TOKEN;
		options.greeting = { {}, "hello", { { "session", std::string("harbour-4f2a") } }, {} };
		gubbins::logic::RedactionInputs inputs;
		inputs.user_names = { "marigold" };
		options.redactor = gubbins::logic::Redactor(inputs);
		options.ask_main = [this] { ++asks; };
		options.begin_ms = begin_ms;
		options.token_ms = token_ms;
		options.calls.push_back({ "echo", [](const JsonObject &arguments) {
									 Answer answer;
									 answer.text = std::string(arguments.text("text").value_or("none"));
									 answer.fields = { { "same", answer.text }, { "number", arguments.number("number").value_or(-1) }, { "yes", true } };
									 return answer;
								 },
				nullptr });
		options.calls.push_back({ "large", [](const JsonObject &) {
									 return Answer{ {}, std::string(OPEN_LIMITS.json_bytes, 'x'), {}, {} };
								 },
				nullptr });
		options.calls.push_back({ "work", nullptr, [this](const JsonObject &arguments, Answer &refusal) -> std::unique_ptr<Work> {
									 const auto steps = arguments.number("steps");
									 if (!steps.has_value()) {
										 refusal = Answer::refusal(code::BAD_VALUE, "No steps.");
										 return nullptr;
									 }
									 return std::make_unique<Steps>(done, *steps, arguments.number("step_us").value_or(0));
								 } });
		options.calls.push_back({ "act", nullptr, [this](const JsonObject &, Answer &) { return std::make_unique<Steps>(done, 1, 0); }, true });
		options.calls.push_back({ "frames", nullptr, [this](const JsonObject &, Answer &) { return std::make_unique<Steps>(done, 3, 0, Work::Progress::NEXT_FRAME); } });
		options.starter = std::move(starter);
		options.ask_end = [this] { ++ends; };
		options.force_end = [this] { ++forced; };
		options.on_client_gone = [this](const std::string &client) { ++(client == "tuner" ? tuner_gone : others_gone); };
		options.starter_first_ms = options.starter_back_ms = options.end_ms = starter_ms;
		desk = std::make_unique<Desk>(std::move(options));
	}
	/// Serves until `is_true`, as the frames of a game do.
	template <typename Condition>
	bool serve_until(const Condition &is_true) {
		return comes_true([&] {
			desk->serve();
			return is_true();
		});
	}

	const std::string address = socket_address(test_folder(), "test", test_name());
	std::atomic<int> asks{ 0 };
	std::atomic<int> done{ 0 };
	std::atomic<int> ends{ 0 };
	std::atomic<int> forced{ 0 };
	/// The name "tuner" left.
	std::atomic<int> tuner_gone{ 0 };
	std::atomic<int> others_gone{ 0 };
	std::unique_ptr<Desk> desk;
};

} // namespace

TEST_CASE("nothing is answered without the token, and three wrong ones end the connection") {
	Game game;
	Client client(game.address);
	CHECK(has(client.ask(R"({"id":4,"call":"echo"})"), R"("id":4,"ok":false,"code":"not_allowed")"));
	CHECK(has(client.ask(R"({"id":5,"call":"hello","token":""})"), "not_allowed"));
	CHECK(has(client.ask(R"({"id":6,"call":"hello","token":"aaaa"})"), "not_allowed"));
	CHECK(client.ends());
	// The game goes on for the one who has it.
	Client known(game.address);
	CHECK(has(known.ask(R"({"id":1,"call":"hello","token":")" + TOKEN + "\"}"), R"("fields":{"session":"harbour-4f2a"})"));
	CHECK(has(known.ask(R"({"id":2,"call":"echo","arguments":{"text":"hi","number":7}})"),
			R"({"id":2,"ok":true,"text":"hi","fields":{"same":"hi","number":7,"yes":true},"main_us":0,"redacted":0})"));
}

TEST_CASE("a client that gives no token is let go, and one that gave it stays") {
	Game game(HUNG_MS, PATIENT_MS);
	Client silent(game.address);
	Client known(game.address);
	REQUIRE(known.greet());
	CHECK(has(silent.next(), "not_allowed"));
	CHECK(silent.ends());
	CHECK(has(known.ask(R"({"id":2,"call":"echo"})"), R"("ok":true)"));
}

TEST_CASE("a stranger may not send more than a token") {
	Game game;
	Client client(game.address);
	CHECK(has(client.ask(R"({"call":"hello","token":")" + std::string(2000, 'a') + "\"}"), "too_long"));
	CHECK(client.ends());
}

TEST_CASE("a client with the token may send more than a token") {
	Game game;
	Client client(game.address);
	REQUIRE(client.greet());
	const std::string text(LOCKED_LIMITS.json_bytes * 10, 'x');
	CHECK(has(client.ask(R"({"id":2,"call":"echo","arguments":{"text":")" + text + "\"}}"), text));
}

TEST_CASE("a request that is wrong gets its reason, and the next one its answer") {
	Game game;
	Client client(game.address);
	REQUIRE(client.greet());
	CHECK(has(client.ask("{"), "bad_value"));
	CHECK(has(client.ask("[]"), "bad_value"));
	CHECK(has(client.ask(R"({"id":2,"call":"none"})"), R"("id":2,"ok":false,"code":"not_found")"));
	CHECK(has(client.ask(R"({"id":3,"call":"work"})"), R"("id":3,"ok":false,"code":"bad_value","text":"No steps.")"));
	CHECK(has(client.ask(R"({"id":4,"call":"large"})"), R"("id":4,"ok":false,"code":"too_long")"));
	CHECK(has(client.ask(R"({"id":5,"call":"echo"})"), R"("id":5,"ok":true)"));
	CHECK(game.asks == 0);
}

TEST_CASE("each text of a reply passes the redactor, and the reply says how much changed") {
	Game game;
	Client client(game.address);
	REQUIRE(client.greet());
	const std::string reply = client.ask(R"({"id":2,"call":"echo","arguments":{"text":"by marigold"}})");
	CHECK_FALSE(has(reply, "marigold"));
	CHECK(has(reply, R"("text":"by <user>","fields":{"same":"by <user>")"));
	CHECK(has(reply, R"("redacted":2)"));
}

TEST_CASE("the main thread does the work it is asked for, once, and is asked once") {
	Game game;
	Client client(game.address);
	REQUIRE(client.greet());
	REQUIRE(client.send(R"({"id":2,"call":"work","arguments":{"steps":3}})"));
	REQUIRE(client.send(R"({"id":3,"call":"work","arguments":{"steps":1}})"));
	REQUIRE(client.send(R"({"id":4,"call":"echo"})"));
	// The worker answers what needs no main thread first.
	CHECK(has(client.next(), R"("id":4)"));
	CHECK(game.asks == 1);
	CHECK(game.done == 0);
	REQUIRE(game.serve_until([&] { return game.done == 4; }));
	CHECK(has(client.next(), R"("text":"worked")"));
	CHECK(has(client.next(), R"("text":"worked")"));
	CHECK_FALSE(game.desk->serve());
	REQUIRE(client.send(R"({"id":5,"call":"work","arguments":{"steps":1}})"));
	CHECK(comes_true([&] { return game.asks == 2; }));
}

TEST_CASE("one turn of the main thread ends in time, and each request gets its turn") {
	Game game;
	Client client(game.address);
	REQUIRE(client.greet());
	REQUIRE(client.send(R"({"id":2,"call":"work","arguments":{"steps":50,"step_us":2000}})"));
	REQUIRE(client.send(R"({"id":3,"call":"work","arguments":{"steps":1}})"));
	REQUIRE(client.send(R"({"id":4,"call":"echo"})"));
	REQUIRE(has(client.next(), R"("id":4)"));
	// A step of 2 ms is past the slice, so each turn does one.
	CHECK(game.desk->serve());
	CHECK(game.done == 1);
	CHECK(game.desk->serve());
	CHECK(has(client.next(), R"("id":3,"ok":true)"));
	CHECK(game.done <= 3);
	REQUIRE(game.serve_until([&] { return game.done == 51; }));
	const std::string reply = client.next();
	CHECK(has(reply, R"("id":2,"ok":true)"));
	// Its own cost: 50 steps of 2 ms or more.
	CHECK_FALSE(has(reply, R"("main_us":0,)"));
}

TEST_CASE("a turn does not begin a step that would end past its slice") {
	Game game;
	Client client(game.address);
	REQUIRE(client.greet());
	REQUIRE(client.send(R"({"id":2,"call":"work","arguments":{"steps":3,"step_us":600}})"));
	REQUIRE(client.send(R"({"id":3,"call":"echo"})"));
	REQUIRE(has(client.next(), R"("id":3)"));
	for (int turn = 1; turn <= 3; ++turn) {
		game.desk->serve();
		CHECK(game.done == turn);
	}
}

TEST_CASE("a request that the main thread does not begin is taken back, and never happens") {
	Game game(PATIENT_MS);
	Client client(game.address);
	REQUIRE(client.greet());
	CHECK(has(client.ask(R"({"id":2,"call":"work","arguments":{"steps":1}})"), R"("id":2,"ok":false,"code":"not_answering")"));
	CHECK(has(client.ask(R"({"id":3,"call":"echo"})"), R"("ok":true)"));
	game.desk->serve();
	CHECK(game.done == 0);
	// The main thread is back: the next request is asked for and served.
	REQUIRE(client.send(R"({"id":4,"call":"work","arguments":{"steps":1}})"));
	REQUIRE(game.serve_until([&] { return game.done == 1; }));
	CHECK(has(client.next(), R"("id":4,"ok":true)"));
}

TEST_CASE("the main thread is silent since it was asked, not since it last had work") {
	Game game(100);
	Client client(game.address);
	REQUIRE(client.greet());
	// Nobody asks for longer than the whole test needs after it.
	std::this_thread::sleep_for(std::chrono::milliseconds(3000));
	const std::string ask = R"({"id":2,"call":"work","arguments":{"steps":1}})";
	const std::int64_t first = number_after(client.ask(ask), R"("silent_ms":)");
	CHECK(first >= 100);
	CHECK(first < 3000);
	// Still silent: the time goes on from the first request.
	CHECK(number_after(client.ask(ask), R"("silent_ms":)") >= first + 100);
}

TEST_CASE("a request that waits behind a long one is taken back too, and never happens") {
	Game game(PATIENT_MS);
	Client client(game.address);
	REQUIRE(client.greet());
	REQUIRE(client.send(R"({"id":2,"call":"work","arguments":{"steps":1,"step_us":2500000}})"));
	REQUIRE(client.send(R"({"id":3,"call":"work","arguments":{"steps":1}})"));
	REQUIRE(client.send(R"({"id":4,"call":"echo"})"));
	REQUIRE(has(client.next(), R"("id":4)"));
	// The main thread takes both, and is in the first when the time of the second is over.
	game.desk->serve();
	CHECK(has(client.next(), R"("id":3,"ok":false,"code":"not_answering")"));
	CHECK(has(client.next(), R"("id":2,"ok":true)"));
	game.desk->serve();
	CHECK(game.done == 1);
}

TEST_CASE("a work that began takes its whole time") {
	Game game(PATIENT_MS);
	Client client(game.address);
	REQUIRE(client.greet());
	REQUIRE(client.send(R"({"id":2,"call":"work","arguments":{"steps":2,"step_us":800000}})"));
	REQUIRE(game.serve_until([&] { return game.done == 2; }));
	CHECK(has(client.next(), R"("id":2,"ok":true)"));
}

TEST_CASE("a request whose client left never happens, nor does the rest of one that began") {
	Game game;
	{
		Client client(game.address);
		REQUIRE(client.greet());
		REQUIRE(client.send(R"({"id":2,"call":"work","arguments":{"steps":1000,"step_us":2000}})"));
		REQUIRE(client.send(R"({"id":3,"call":"work","arguments":{"steps":1}})"));
		REQUIRE(game.serve_until([&] { return game.done >= 1; }));
	}
	// The worker learns of it in its own time. Then nothing more is done.
	CHECK(comes_true([&] { return !game.desk->serve(); }));
	CHECK(game.done < 1000);
	// The desk still serves the next client.
	Client next(game.address);
	REQUIRE(next.greet());
	CHECK(has(next.ask(R"({"id":2,"call":"echo"})"), R"("ok":true)"));
}

TEST_CASE("sixteen requests wait, and one more is told to come later") {
	Game game;
	Client client(game.address);
	REQUIRE(client.greet());
	for (std::size_t index = 0; index < Desk::MOST_REQUESTS; ++index) {
		REQUIRE(client.send(R"({"id":2,"call":"work","arguments":{"steps":1}})"));
	}
	CHECK(has(client.ask(R"({"id":3,"call":"work","arguments":{"steps":1}})"), R"("id":3,"ok":false,"code":"busy")"));
	REQUIRE(game.serve_until([&] { return game.done == static_cast<int>(Desk::MOST_REQUESTS); }));
	for (std::size_t index = 0; index < Desk::MOST_REQUESTS; ++index) {
		CHECK(has(client.next(), R"("id":2,"ok":true)"));
	}
	REQUIRE(client.send(R"({"id":4,"call":"work","arguments":{"steps":1}})"));
	REQUIRE(game.serve_until([&] { return game.done == static_cast<int>(Desk::MOST_REQUESTS) + 1; }));
	CHECK(has(client.next(), R"("id":4,"ok":true)"));
}

TEST_CASE("a desk ends at once, with a request that waits and a client that is there") {
	Game game;
	Client client(game.address);
	REQUIRE(client.greet());
	REQUIRE(client.send(R"({"id":2,"call":"work","arguments":{"steps":1}})"));
	REQUIRE(comes_true([&] { return game.asks == 1; }));
	game.desk.reset();
	CHECK(client.ends());
	CHECK(game.done == 0);
}

TEST_CASE("a client is gone with its last connection, and not before") {
	Game game;
	Client reader(game.address);
	REQUIRE(reader.greet("reader"));
	auto first = std::make_unique<Client>(game.address);
	auto second = std::make_unique<Client>(game.address);
	REQUIRE(first->greet("tuner"));
	REQUIRE(second->greet("tuner"));
	first.reset();
	// One that gave no token has no name to lose.
	{
		Client stranger(game.address);
		CHECK(has(stranger.ask(R"({"id":1,"call":"hello","token":"aaaa","client":"tuner"})"), "not_allowed"));
	}
	REQUIRE(has(reader.ask(R"({"id":2,"call":"echo"})"), R"("ok":true)"));
	CHECK(game.tuner_gone == 0);
	second.reset();
	REQUIRE(comes_true([&] { return game.tuner_gone == 1; }));
	CHECK(game.others_gone == 0);
}

TEST_CASE("work that waits for a frame does one step in each") {
	Game game;
	Client client(game.address);
	REQUIRE(client.greet());
	REQUIRE(client.send(R"({"id":2,"call":"frames"})"));
	REQUIRE(comes_true([&] { return game.asks == 1; }));
	CHECK(game.desk->serve());
	CHECK(game.done == 1);
	CHECK(game.desk->serve());
	CHECK(game.done == 2);
	CHECK_FALSE(game.desk->serve());
	CHECK(has(client.next(), R"("id":2,"ok":true)"));
}

TEST_CASE("every client but the one that acted is told of it") {
	Game game;
	Client one(game.address);
	Client again(game.address);
	Client other(game.address);
	REQUIRE(one.greet("one"));
	REQUIRE(again.greet("one"));
	REQUIRE(other.greet("other"));
	CHECK_FALSE(has(other.ask(R"({"id":2,"call":"echo"})"), "other_action"));
	REQUIRE(one.send(R"({"id":2,"call":"act"})"));
	REQUIRE(game.serve_until([&] { return game.done == 1; }));
	CHECK_FALSE(has(one.next(), "other_action"));
	CHECK_FALSE(has(again.ask(R"({"id":3,"call":"echo"})"), "other_action"));
	CHECK(has(other.ask(R"({"id":3,"call":"echo"})"), R"("other_action":"act","other_action_ms":)"));
}

TEST_CASE("a game without its starter is asked to end, and then ended by force") {
	Game game(HUNG_MS, HUNG_MS, TOKEN, PATIENT_MS);
	{
		Client starter(game.address);
		REQUIRE(starter.greet("one", TOKEN));
		// Longer than it would wait alone.
		std::this_thread::sleep_for(std::chrono::milliseconds(PATIENT_MS * 3 / 2));
		CHECK(game.ends == 0);
	}
	{
		// It may come back, and a client that is not the starter does not count.
		Client starter(game.address);
		REQUIRE(starter.greet("one", TOKEN));
		std::this_thread::sleep_for(std::chrono::milliseconds(PATIENT_MS * 3 / 2));
		CHECK(game.ends == 0);
	}
	Client other(game.address);
	REQUIRE(other.greet("other", "wrong"));
	REQUIRE(comes_true([&] { return game.ends == 1; }));
	CHECK(game.forced == 0);
	REQUIRE(comes_true([&] { return game.forced == 1; }));
	CHECK(has(other.ask(R"({"id":3,"call":"echo"})"), R"("ok":true)"));
	CHECK(game.ends == 1);
}

TEST_CASE("a starter that never comes counts as gone, and a game without one stays") {
	Game lonely(HUNG_MS, HUNG_MS, TOKEN, 50);
	Game free(HUNG_MS, HUNG_MS, {}, 50);
	REQUIRE(comes_true([&] { return lonely.forced == 1; }));
	CHECK(free.ends == 0);
}
