#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "modules/remote/logic/json.h"

namespace gubbins::pitwall {

/// Whether the client still wants the answer of a call. The call asks, and sleeps in it, so it ends soon after.
class Interest {
public:
	bool has_ended() const;
	/// Sleeps, but not past the end of the interest. Answers whether the client still wants the answer.
	bool sleep(std::int64_t ms) const;
	void end();

private:
	mutable std::mutex mutex_;
	mutable std::condition_variable changed_;
	bool ended_ = false;
};

/// What a tool answers: a text for the agent. A wrong request of the agent is an error here too, so it can correct itself.
struct ToolAnswer {
	std::string text;
	bool is_error = false;
	/// The bytes of a picture file, or empty, and what kind of file it is.
	std::string picture{};
	std::string picture_type{};
};

/// Runs the tool `name`. Its arguments fit the tool's definition. Several calls run at once, each on a thread of its own.
using RunTool = std::function<ToolAnswer(const std::string &name, const remote::JsonObject &arguments, const Interest &interest)>;

/// The Model Context Protocol over lines of text, for clients of two eras. A request of the revision 2026-07-28 names its
/// version itself and needs no other request before it. An older client begins with `initialize`. The era is read from
/// each request, so nothing depends on an earlier one.
class McpServer {
public:
	/// The newest first.
	static constexpr std::string_view MODERN_VERSION = "2026-07-28";
	/// The older revisions served. 2025-03-26 is not: it alone lets a client send several messages in one.
	static constexpr std::string_view OLDER_VERSIONS[] = { "2025-11-25", "2025-06-18", "2024-11-05" };
	/// The longest line of a client. A call's arguments are far shorter.
	static constexpr std::size_t MOST_LINE_BYTES = std::size_t{ 1 } << 20;
	/// The most calls at once. A call may wait for a minute, so an agent can have several.
	static constexpr std::size_t MOST_CALLS = 8;

	struct Options {
		std::string version;
		std::string instructions;
		/// The definitions of the tools as a JSON array, in the order that a client sees.
		std::string tools;
		RunTool run;
		/// Adds to an error of a tool where the agent finds help. Empty: nothing is added.
		std::function<ToolAnswer(ToolAnswer answer, std::string_view tool, const remote::JsonObject &arguments)> with_help;
		/// Takes one message, without its line end. Never called twice at once.
		std::function<void(const std::string &line)> write;
	};

	explicit McpServer(Options options);
	/// Ends the interest in every call, and waits for their threads.
	~McpServer();
	McpServer(const McpServer &) = delete;
	McpServer &operator=(const McpServer &) = delete;

	/// Takes one line of the client. From one thread.
	void take(std::string_view line);

private:
	struct Request;
	struct Call {
		std::thread thread;
		std::shared_ptr<Interest> interest;
		/// Set as the last thing that the thread does.
		std::shared_ptr<std::atomic<bool>> is_over;
	};

	void answer(const Request &request);
	void call_tool(const Request &request, remote::JsonDocument document);
	void cancel(const remote::JsonObject &parameters);
	void finish(const std::string &id, const Interest &interest, const std::string &line);
	void write(const std::string &line);
	/// Forgets the calls whose thread is over. Never waits for one that a client cancelled and that still works.
	void drop_ended();

	Options options_;
	remote::JsonDocument tools_;
	std::mutex mutex_;
	/// The calls under way by the JSON text of their id, so 1 and "1" are two.
	std::map<std::string, Call> calls_;
	/// The calls that were answered or cancelled, until their thread is over.
	std::vector<Call> ended_;
};

} // namespace gubbins::pitwall
