// Pins the Model Context Protocol of the pitwall program, for a client of each era. The regressions each catches: a wrong
// version accepted, or refused with another error; a field that one era needs missing, or sent to the other; a message
// that nobody asked for; an answer to a cancelled call; a call that holds up the next one; a wrong argument that reaches
// a tool; an end of the program that waits for a call.
#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "pitwall/mcp_server.h"
#include "remote_support.h"

using namespace gubbins::pitwall;
using gubbins::remote::comes_true;
using gubbins::remote::HUNG_MS;
using gubbins::remote::JsonObject;

namespace {

const std::string TOOLS = R"([{"name":"echo","description":"Says it.","inputSchema":{"type":"object","additionalProperties":false,)"
						  R"("properties":{"text":{"type":"string"},"wait":{"type":"boolean"}}}}])";
const std::string META =
		R"("_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}})";
const std::string INFO = R"({"io.modelcontextprotocol/serverInfo":{"name":"pitwall","title":"Pitwall","version":"1.2.3"}})";

bool has(const std::string &text, const std::string &part) {
	return text.find(part) != std::string::npos;
}

/// A server whose one tool gives its text back, or waits until nobody wants its answer.
struct Server {
	Server() {
		McpServer::Options options;
		options.version = "1.2.3";
		options.instructions = "Look first.";
		options.tools = TOOLS;
		options.run = [this](const std::string &name, const JsonObject &arguments, const Interest &interest) {
			++begun;
			if (arguments.flag("wait").value_or(false)) {
				while (interest.sleep(HUNG_MS)) {
				}
				++given_up;
			}
			const std::string text(arguments.text("text").value_or("nothing"));
			if (text == "deaf") {
				comes_true([this] { return lets_go.load(); });
			}
			if (text.starts_with("picture")) {
				return ToolAnswer{ "seen", false, text.substr(7), "image/png" };
			}
			return ToolAnswer{ name + ": " + text, text == "bad" };
		};
		options.write = [this](const std::string &line) {
			const std::lock_guard lock(mutex);
			lines.push_back(line);
		};
		mcp = std::make_unique<McpServer>(std::move(options));
	}
	std::size_t count() {
		const std::lock_guard lock(mutex);
		return lines.size();
	}
	/// The next message that nobody read yet.
	std::string next() {
		REQUIRE(comes_true([&] { return count() > read; }));
		const std::lock_guard lock(mutex);
		return lines[read++];
	}
	std::string ask(const std::string &line) {
		mcp->take(line);
		return next();
	}

	std::atomic<int> begun{ 0 };
	std::atomic<int> given_up{ 0 };
	/// Ends the call that asks nobody whether its answer is wanted.
	std::atomic<bool> lets_go{ false };
	std::mutex mutex;
	std::vector<std::string> lines;
	std::size_t read = 0;
	std::unique_ptr<McpServer> mcp;
};

std::string request(const std::string &id, const std::string &method, const std::string &parameters) {
	return R"({"jsonrpc":"2.0","id":)" + id + R"(,"method":")" + method + R"(","params":{)" + parameters + "}}";
}

const std::string WAITING = R"("name":"echo","arguments":{"wait":true})";

} // namespace

TEST_CASE("a client of the new revision needs no handshake") {
	Server server;
	CHECK(server.ask(request(R"("a")", "tools/list", META)) ==
			R"({"jsonrpc":"2.0","id":"a","result":{"resultType":"complete","_meta":)" + INFO + R"(,"tools":)" + TOOLS +
					R"(,"ttlMs":3600000,"cacheScope":"public"}})");
	CHECK(server.ask(request("7", "tools/call", META + R"(,"name":"echo","arguments":{"text":"hi"})")) ==
			R"({"jsonrpc":"2.0","id":7,"result":{"resultType":"complete","_meta":)" + INFO +
					R"(,"content":[{"type":"text","text":"echo: hi"}],"isError":false}})");
	const auto picture = [&server](const std::string &bytes) {
		return server.ask(request("9", "tools/call", META + R"(,"name":"echo","arguments":{"text":"picture)" + bytes + R"("})"));
	};
	CHECK(has(picture("abc"), R"("content":[{"type":"text","text":"seen"},{"type":"image","data":"YWJj","mimeType":"image/png"}],"isError":false)"));
	CHECK(has(picture("ab"), R"("data":"YWI=")"));
	CHECK(has(picture("a"), R"("data":"YQ==")"));
	CHECK(has(picture("\xC3\xBF?>"), R"("data":"w78/Pg==")"));
	CHECK_FALSE(has(picture(""), "image"));
	CHECK(server.ask(request("8", "server/discover", META)) ==
			R"({"jsonrpc":"2.0","id":8,"result":{"resultType":"complete","_meta":)" + INFO +
					R"(,"supportedVersions":["2026-07-28","2025-11-25","2025-06-18","2024-11-05"],"capabilities":{"tools":{}},)" +
					R"("instructions":"Look first.","ttlMs":3600000,"cacheScope":"public"}})");
}

TEST_CASE("a version of the new era that is not known is refused with those that are") {
	Server server;
	const std::string meta =
			R"("_meta":{"io.modelcontextprotocol/protocolVersion":"2031-01-01","io.modelcontextprotocol/clientCapabilities":{}})";
	for (const char *method : { "server/discover", "tools/list", "tools/call" }) {
		CHECK(server.ask(request("1", method, meta + R"(,"name":"echo")")) ==
				R"({"jsonrpc":"2.0","id":1,"error":{"code":-32022,"message":"Unsupported protocol version","data":{"supported":)"
				R"(["2026-07-28","2025-11-25","2025-06-18","2024-11-05"],"requested":"2031-01-01"}}})");
	}
	CHECK(server.begun == 0);
	// What the new revision requires of each request.
	CHECK(has(server.ask(request("2", "tools/list", R"("_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28"})")),
			R"("id":2,"error":{"code":-32602)"));
	CHECK(has(server.ask(request("3", "server/discover", "")), R"("id":3,"error":{"code":-32602)"));
}

TEST_CASE("an older client gets its handshake, and answers in its own form") {
	Server server;
	const auto version_for = [&](const std::string &asked) {
		return server.ask(request("0", "initialize", R"("protocolVersion":")" + asked + R"(","capabilities":{})"));
	};
	CHECK(version_for("2025-06-18") ==
			R"({"jsonrpc":"2.0","id":0,"result":{"protocolVersion":"2025-06-18","capabilities":{"tools":{}},)"
			R"("serverInfo":{"name":"pitwall","title":"Pitwall","version":"1.2.3"},"instructions":"Look first."}})");
	CHECK(has(version_for("2024-11-05"), R"("protocolVersion":"2024-11-05")"));
	CHECK(has(version_for("2025-03-26"), R"("protocolVersion":"2025-11-25")"));
	server.mcp->take(R"({"jsonrpc":"2.0","method":"notifications/initialized"})");
	CHECK(server.ask(request("1", "ping", "")) == R"({"jsonrpc":"2.0","id":1,"result":{}})");
	CHECK(server.ask(request("2", "tools/list", "")) == R"({"jsonrpc":"2.0","id":2,"result":{"tools":)" + TOOLS + "}}");
	CHECK(server.ask(request("3", "tools/call", R"("_meta":{"progressToken":1},"name":"echo")")) ==
			R"({"jsonrpc":"2.0","id":3,"result":{"content":[{"type":"text","text":"echo: nothing"}],"isError":false}})");
	CHECK(server.count() == server.read);
}

TEST_CASE("a wrong message gets its error, and what needs no answer gets none") {
	Server server;
	CHECK(has(server.ask("{"), R"({"jsonrpc":"2.0","error":{"code":-32700)"));
	CHECK(has(server.ask("[]"), R"("code":-32600)"));
	CHECK(has(server.ask(R"({"jsonrpc":"2.0","id":null,"method":"ping"})"), R"("code":-32600)"));
	CHECK(has(server.ask(std::string(McpServer::MOST_LINE_BYTES + 1, ' ')), R"("code":-32600)"));
	CHECK(has(server.ask(request("4", "resources/list", "")), R"("id":4,"error":{"code":-32601)"));
	CHECK(has(server.ask(request("5", "tools/call", R"("name":"fly")")), R"("id":5,"error":{"code":-32602,"message":"Unknown tool: fly")"));
	for (const char *silent : { "", "\r", R"({"jsonrpc":"2.0","method":"notifications/unknown"})", R"({"jsonrpc":"2.0","id":9,"result":{}})",
				 R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":55}})",
				 R"({"jsonrpc":"2.0","method":"notifications/cancelled"})" }) {
		server.mcp->take(silent);
	}
	CHECK(server.ask(request("6", "ping", "") + "\r") == R"({"jsonrpc":"2.0","id":6,"result":{}})");
	CHECK(server.count() == server.read);
}

TEST_CASE("a wrong argument is an answer that the agent can read, and reaches no tool") {
	Server server;
	const std::string reply = server.ask(request("1", "tools/call", R"("name":"echo","arguments":{"text":5})"));
	CHECK(has(reply, "bad_value: `text` must be of the type string."));
	CHECK(has(reply, R"("isError":true)"));
	CHECK(server.begun == 0);
	CHECK(has(server.ask(request("2", "tools/call", R"("name":"echo","arguments":{"text":"bad"})")), R"("isError":true)"));
}

TEST_CASE("a call that waits holds up no other, and a cancelled one gets no answer") {
	Server server;
	server.mcp->take(request("1", "tools/call", WAITING));
	server.mcp->take(request(R"("1")", "tools/call", WAITING));
	REQUIRE(comes_true([&] { return server.begun == 2; }));
	CHECK(has(server.ask(request("2", "tools/call", R"("name":"echo")")), R"("id":2)"));
	CHECK(has(server.ask(request("1", "tools/call", R"("name":"echo")")), R"("id":1,"error":{"code":-32600)"));
	// The number 1 ends, and not the text "1".
	server.mcp->take(R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":1,"reason":"late"}})");
	REQUIRE(comes_true([&] { return server.given_up == 1; }));
	server.mcp->take(R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":"1"}})");
	REQUIRE(comes_true([&] { return server.given_up == 2; }));
	// The end waits for both threads, so an answer of theirs would be here.
	server.mcp.reset();
	CHECK(server.count() == server.read);
}

TEST_CASE("a cancelled call that still works holds up nobody, and keeps its place") {
	Server server;
	server.mcp->take(request("1", "tools/call", R"("name":"echo","arguments":{"text":"deaf"})"));
	REQUIRE(comes_true([&] { return server.begun == 1; }));
	server.mcp->take(R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":1}})");
	const auto asked = std::chrono::steady_clock::now();
	server.mcp->take(request("2", "ping", ""));
	CHECK(std::chrono::steady_clock::now() - asked < std::chrono::milliseconds(HUNG_MS / 2));
	CHECK(server.next() == R"({"jsonrpc":"2.0","id":2,"result":{}})");
	for (std::size_t index = 1; index < McpServer::MOST_CALLS; ++index) {
		server.mcp->take(request(std::to_string(index + 10), "tools/call", WAITING));
	}
	CHECK(has(server.ask(request("99", "tools/call", R"("name":"echo")")), "busy: "));
	server.lets_go = true;
	server.mcp.reset();
	CHECK(server.count() == server.read);
}

TEST_CASE("one call too many is told to wait, and the end of the server ends them all") {
	Server server;
	for (std::size_t index = 0; index < McpServer::MOST_CALLS; ++index) {
		server.mcp->take(request(std::to_string(index), "tools/call", WAITING));
	}
	CHECK(has(server.ask(request("99", "tools/call", R"("name":"echo")")), "busy: "));
	server.mcp.reset();
	CHECK(server.given_up == static_cast<int>(McpServer::MOST_CALLS));
	CHECK(server.count() == server.read);
}
