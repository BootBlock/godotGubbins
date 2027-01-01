#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "core/logic/redactor.h"
#include "modules/remote/logic/json.h"
#include "modules/remote/logic/message.h"
#include "modules/remote/logic/rights.h"
#include "modules/remote/platform/local_socket.h"

namespace gubbins::remote {

/// What a request gets.
struct Answer {
	using Value = std::variant<std::string, std::int64_t, bool>;

	/// One of `code` for a refusal, or empty.
	std::string code;
	/// The answer for an agent to read, or the reason of the refusal with the next step.
	std::string text;
	/// What the program at the other end reads, by its name.
	std::vector<std::pair<const char *, Value>> fields;
	/// Raw bytes: a picture, or the numbers of a record.
	std::string block{};
	/// A text that may be too long for the JSON of a message. It goes as the block, so an answer has only one of the two.
	/// Its strings of the game are marked (`marked_string`).
	logic::TextEntries long_text{};
	/// The messages of a log. They go as `text`, which must be empty.
	logic::TextEntries messages{};
	/// How many private values are gone from it already.
	std::int64_t redacted = 0;

	static Answer refusal(const char *code, std::string text) { return { code, std::move(text), {} }; }
};

/// One request that needs the main thread. It keeps plain values and nothing of the engine's, because either thread may
/// let it go.
class Work {
public:
	virtual ~Work() = default;
	enum class Progress : std::uint8_t {
		DONE,
		GOES_ON, ///< The next part can follow at once.
		NEXT_FRAME, ///< The next part must wait for a later frame of the game.
	};

	/// The main thread's: does a part that takes far less than `Desk::SLICE_USEC`. Makes no text.
	virtual Progress step() = 0;
	/// The worker's, once after the last step.
	virtual Answer answer() = 0;
	/// The worker's, where the main thread did not begin in time. The desk has waited for it for `silent_ms`. By
	/// default a refusal.
	virtual Answer not_begun(std::int64_t silent_ms) const;
};

/// A request that the desk knows: one of the two functions answers it. Both run on the worker.
struct Call {
	std::string name;
	/// Answers at once, whatever the main thread does.
	std::function<Answer(const JsonObject &arguments)> now;
	/// Gives the work for the main thread, or null with the reason in `refusal`.
	std::function<std::unique_ptr<Work>(const JsonObject &arguments, Answer &refusal)> work;
	/// Changes what the game does, so every other client is told of it.
	bool acts = false;
	/// What the person must allow for it: a picture shows what the redactor cannot rewrite.
	bool Rights::*needs = nullptr;
};

/// The game's end of the link. Its worker thread owns the socket, checks the token, and answers each request, with the
/// main thread's help where it needs that. The worker never waits for the main thread: a request that the main thread
/// did not begin in time is taken back and answered without it, and then nothing of it happens later.
///
/// A request is a message whose JSON has `id` (a number that comes back in its reply), `call` and `arguments`. The first
/// one must be `hello` with the token, and with `client`, a name of the program that no other one has. `allow_picture`
/// and `allow_change` in it say that the person allowed pictures and changes of the game. `starter` in it is
/// the one-time value of the game's start: the game ends itself when no connection that gave it is left. A reply has `id`, `ok`, `code` for a refusal, `text`, `fields`, `main_us` (what it
/// cost the main thread) and `redacted` (how many texts the redactor changed). Where another client acted on the game in
/// the last minute, it also has `other_action` and `other_action_ms`, the time since then.
class Desk {
public:
	/// The requests under way, of all connections together.
	static constexpr std::size_t MOST_REQUESTS = 16;
	static constexpr int MOST_WRONG_TOKENS = 3;
	/// The longest that one `serve` works. Only a step that takes longer than those before it can pass it.
	static constexpr std::int64_t SLICE_USEC = 1'000;
	/// How long the clients are told of what another one did.
	static constexpr std::int64_t TOLD_MS = 60'000;

	struct Options {
		std::unique_ptr<LocalSocket> socket;
		std::string token;
		/// What `hello` tells of the game.
		Answer greeting;
		std::vector<Call> calls;
		/// Every text of a reply passes it.
		logic::Redactor redactor;
		/// Asks the main thread to call `serve`. The worker's.
		std::function<void()> ask_main;
		/// How long the main thread may take to begin a request.
		std::int64_t begin_ms = 2'000;
		/// How long a connection may stay without its token.
		std::int64_t token_ms = 5'000;

		/// Tells that the last connection of the client with this name closed. The worker's.
		std::function<void(const std::string &client)> on_client_gone;

		/// The one-time value of who started the game, or empty for a game that belongs to no program.
		std::string starter;
		/// Asks the main thread to end the game, because its starter is gone. The worker's.
		std::function<void()> ask_end;
		/// Ends the process at once, because the main thread did not. The worker's.
		std::function<void()> force_end;
		/// How long the starter may take for its first connection, how long the game waits for it to come back, and how long
		/// the main thread may take to end the game.
		std::int64_t starter_first_ms = 20'000;
		std::int64_t starter_back_ms = 5'000;
		std::int64_t end_ms = 5'000;
	};

	/// Starts the worker.
	explicit Desk(Options options);
	/// Stops the worker. The main thread's.
	~Desk();
	Desk(const Desk &) = delete;
	Desk &operator=(const Desk &) = delete;

	/// The main thread's: works on the requests that wait, each in its turn, for `SLICE_USEC`. Answers whether more is left,
	/// which the caller must serve in its next frame: `ask_main` is not called for it.
	bool serve();

private:
	class Worker;

	struct Job {
		enum class State : std::uint8_t {
			WAITING,
			BEGUN, ///< The main thread has it, for as long as it takes.
			TAKEN_BACK, ///< The main thread must not begin it.
		};

		ConnectionId connection = 0;
		std::int64_t request = 0;
		std::unique_ptr<Work> work;
		/// The call, which lives as long as the desk.
		const Call *call = nullptr;
		std::atomic<State> state{ State::WAITING };
		/// Nobody waits for it any more.
		std::atomic<bool> dropped{ false };
		std::chrono::steady_clock::time_point begin_by;
		std::int64_t main_usec = 0;
	};
	using Jobs = std::deque<std::shared_ptr<Job>>;

	Options options_;
	std::atomic<bool> stops_{ false };
	/// When the main thread last served the desk (`steady_clock`).
	std::atomic<std::chrono::steady_clock::time_point> served_;

	std::mutex mutex_;
	/// Under the mutex: what the worker gave and the main thread has not taken, what the main thread finished, and whether
	/// a `serve` is on its way.
	Jobs asked_;
	Jobs done_;
	bool main_asked_ = false;

	/// The main thread's.
	Jobs serving_;
	bool is_serving_ = false;

	std::thread thread_;
};

} // namespace gubbins::remote
