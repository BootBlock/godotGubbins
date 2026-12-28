#include "pitwall/mcp_server.h"

#include <algorithm>
#include <chrono>
#include <iterator>
#include <optional>
#include <utility>

#include "pitwall/schema_check.h"

namespace gubbins::pitwall {

using remote::JsonDocument;
using remote::JsonDraft;
using remote::JsonObject;

namespace {

constexpr const char *VERSION_KEY = "io.modelcontextprotocol/protocolVersion";
constexpr const char *CAPABILITIES_KEY = "io.modelcontextprotocol/clientCapabilities";
constexpr const char *SERVER_KEY = "io.modelcontextprotocol/serverInfo";
/// The tools and the server's description never change while the program runs, and are the same for every user.
constexpr std::int64_t FRESH_MS = 3'600'000;

// The codes of JSON-RPC, and one of the Model Context Protocol.
constexpr int NOT_JSON = -32700;
constexpr int INVALID_REQUEST = -32600;
constexpr int UNKNOWN_METHOD = -32601;
constexpr int INVALID_PARAMETERS = -32602;
constexpr int UNSUPPORTED_VERSION = -32022;

/// `value` as JSON text.
std::string json_of(yyjson_val *value) {
	std::size_t size = 0;
	const std::unique_ptr<char, remote::FreeJson> text(yyjson_val_write(value, YYJSON_WRITE_NOFLAG, &size));
	return text == nullptr ? std::string() : std::string(text.get(), size);
}

/// A message to the client under way. Its texts must stay until it is written.
struct Message {
	JsonDraft draft;
	yyjson_mut_val *root = remote::start_object(draft);
	yyjson_mut_val *body = nullptr;

	/// `id` is the JSON text of the request's id, or empty where none could be read.
	Message(const std::string &id, const char *body_name) {
		remote::add_text(draft, root, "jsonrpc", "2.0");
		if (!id.empty()) {
			yyjson_mut_obj_add_val(draft.get(), root, "id", yyjson_mut_rawn(draft.get(), id.data(), id.size()));
		}
		body = yyjson_mut_obj_add_obj(draft.get(), root, body_name);
	}
	std::string line() const { return remote::written(draft); }
};

yyjson_mut_val *add_server_info(Message &message, yyjson_mut_val *parent, const char *name, const std::string &version) {
	yyjson_mut_val *info = yyjson_mut_obj_add_obj(message.draft.get(), parent, name);
	remote::add_text(message.draft, info, "name", "pitwall");
	remote::add_text(message.draft, info, "title", "Pitwall");
	remote::add_text(message.draft, info, "version", version);
	return info;
}

/// The start of an answer in the form of the request's era.
Message result_of(const std::string &id, bool is_modern, const std::string &version) {
	Message message(id, "result");
	if (is_modern) {
		remote::add_text(message.draft, message.body, "resultType", "complete");
		yyjson_mut_val *meta = yyjson_mut_obj_add_obj(message.draft.get(), message.body, "_meta");
		add_server_info(message, meta, SERVER_KEY, version);
	}
	return message;
}

void add_caching(Message &message) {
	yyjson_mut_obj_add_int(message.draft.get(), message.body, "ttlMs", FRESH_MS);
	remote::add_text(message.draft, message.body, "cacheScope", "public");
}

void add_capabilities(Message &message) {
	yyjson_mut_val *capabilities = yyjson_mut_obj_add_obj(message.draft.get(), message.body, "capabilities");
	yyjson_mut_obj_add_obj(message.draft.get(), capabilities, "tools");
}

void add_versions(Message &message, yyjson_mut_val *parent, const char *name) {
	yyjson_mut_val *versions = yyjson_mut_obj_add_arr(message.draft.get(), parent, name);
	yyjson_mut_arr_add_strn(message.draft.get(), versions, McpServer::MODERN_VERSION.data(), McpServer::MODERN_VERSION.size());
	for (const std::string_view version : McpServer::OLDER_VERSIONS) {
		yyjson_mut_arr_add_strn(message.draft.get(), versions, version.data(), version.size());
	}
}

std::string error_line(const std::string &id, int code, std::string_view text) {
	Message message(id, "error");
	yyjson_mut_obj_add_int(message.draft.get(), message.body, "code", code);
	remote::add_text(message.draft, message.body, "message", text);
	return message.line();
}

std::string base64(std::string_view bytes) {
	constexpr std::string_view LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::string text;
	text.reserve((bytes.size() + 2) / 3 * 4);
	for (std::size_t at = 0; at < bytes.size(); at += 3) {
		const std::size_t count = std::min<std::size_t>(3, bytes.size() - at);
		std::uint32_t group = 0;
		for (std::size_t index = 0; index < 3; ++index) {
			group = group << 8 | (index < count ? static_cast<unsigned char>(bytes[at + index]) : 0U);
		}
		for (std::size_t index = 0; index < 4; ++index) {
			text += index <= count ? LETTERS[group >> (18 - 6 * index) & 63U] : '=';
		}
	}
	return text;
}

std::string tool_line(const std::string &id, bool is_modern, const std::string &version, const ToolAnswer &answer) {
	Message message = result_of(id, is_modern, version);
	yyjson_mut_val *content = yyjson_mut_obj_add_arr(message.draft.get(), message.body, "content");
	yyjson_mut_val *part = yyjson_mut_arr_add_obj(message.draft.get(), content);
	remote::add_text(message.draft, part, "type", "text");
	remote::add_text(message.draft, part, "text", answer.text);
	const std::string picture = base64(answer.picture);
	if (!picture.empty()) {
		part = yyjson_mut_arr_add_obj(message.draft.get(), content);
		remote::add_text(message.draft, part, "type", "image");
		remote::add_text(message.draft, part, "data", picture);
		remote::add_text(message.draft, part, "mimeType", answer.picture_type);
	}
	yyjson_mut_obj_add_bool(message.draft.get(), message.body, "isError", answer.is_error);
	return message.line();
}

} // namespace

bool Interest::has_ended() const {
	const std::lock_guard lock(mutex_);
	return ended_;
}

bool Interest::sleep(std::int64_t ms) const {
	std::unique_lock lock(mutex_);
	return !changed_.wait_for(lock, std::chrono::milliseconds(ms), [this] { return ended_; });
}

void Interest::end() {
	{
		const std::lock_guard lock(mutex_);
		ended_ = true;
	}
	changed_.notify_all();
}

/// A request of the client, whose views end with its document.
struct McpServer::Request {
	std::string id;
	std::string_view method;
	yyjson_val *parameters_value = nullptr;
	JsonObject parameters;
	bool is_modern = false;
};

McpServer::McpServer(Options options) : options_(std::move(options)), tools_(remote::read_json(options_.tools)) {}

McpServer::~McpServer() {
	std::vector<Call> calls;
	{
		const std::lock_guard lock(mutex_);
		for (auto &[id, call] : calls_) {
			call.interest->end();
			ended_.push_back(std::move(call));
		}
		calls_.clear();
		calls.swap(ended_);
	}
	for (Call &call : calls) {
		call.thread.join();
	}
}

void McpServer::take(std::string_view line) {
	drop_ended();
	if (!line.empty() && line.back() == '\r') {
		line.remove_suffix(1);
	}
	if (line.empty()) {
		return;
	}
	if (line.size() > MOST_LINE_BYTES) {
		write(error_line({}, INVALID_REQUEST, "The message is too long."));
		return;
	}
	JsonDocument document = remote::read_json(line);
	if (document == nullptr) {
		write(error_line({}, NOT_JSON, "The message is not JSON."));
		return;
	}
	yyjson_val *root = yyjson_doc_get_root(document.get());
	const JsonObject message(root);
	const std::optional<std::string_view> method = message.text("method");
	yyjson_val *id = yyjson_obj_get(root, "id");
	const bool has_id = yyjson_is_str(id) || yyjson_is_int(id);
	Request request;
	request.id = has_id ? json_of(id) : std::string();
	if (!method.has_value()) {
		// An answer needs none: this server asks the client nothing.
		if (yyjson_obj_get(root, "result") == nullptr && yyjson_obj_get(root, "error") == nullptr) {
			write(error_line(request.id, INVALID_REQUEST, "The message has no `method`."));
		}
		return;
	}
	request.method = *method;
	request.parameters_value = yyjson_obj_get(root, "params");
	request.parameters = JsonObject(request.parameters_value);
	if (id == nullptr) {
		if (request.method == "notifications/cancelled") {
			cancel(request.parameters);
		}
		return;
	}
	if (!has_id) {
		write(error_line({}, INVALID_REQUEST, "The `id` must be a text or a whole number."));
		return;
	}
	const JsonObject meta = request.parameters.object("_meta");
	const std::optional<std::string_view> version = meta.text(VERSION_KEY);
	request.is_modern = version.has_value();
	if (request.is_modern && *version != MODERN_VERSION) {
		Message error(request.id, "error");
		yyjson_mut_obj_add_int(error.draft.get(), error.body, "code", UNSUPPORTED_VERSION);
		remote::add_text(error.draft, error.body, "message", "Unsupported protocol version");
		yyjson_mut_val *data = yyjson_mut_obj_add_obj(error.draft.get(), error.body, "data");
		add_versions(error, data, "supported");
		remote::add_text(error.draft, data, "requested", *version);
		write(error.line());
		return;
	}
	if (request.is_modern && !meta.object(CAPABILITIES_KEY).is_there()) {
		write(error_line(request.id, INVALID_PARAMETERS, std::string("`_meta` needs `") + CAPABILITIES_KEY + "`."));
		return;
	}
	if (request.method == "tools/call") {
		call_tool(request, std::move(document));
		return;
	}
	answer(request);
}

void McpServer::answer(const Request &request) {
	if (request.method == "server/discover") {
		if (!request.is_modern) {
			write(error_line(request.id, INVALID_PARAMETERS, std::string("`_meta` needs `") + VERSION_KEY + "`."));
			return;
		}
		Message message = result_of(request.id, true, options_.version);
		add_versions(message, message.body, "supportedVersions");
		add_capabilities(message);
		remote::add_text(message.draft, message.body, "instructions", options_.instructions);
		add_caching(message);
		write(message.line());
	} else if (request.method == "tools/list") {
		Message message = result_of(request.id, request.is_modern, options_.version);
		yyjson_mut_obj_add_val(message.draft.get(), message.body, "tools",
				yyjson_mut_rawn(message.draft.get(), options_.tools.data(), options_.tools.size()));
		if (request.is_modern) {
			add_caching(message);
		}
		write(message.line());
	} else if (request.method == "initialize" && !request.is_modern) {
		const std::string_view asked = request.parameters.text("protocolVersion").value_or("");
		const auto known = std::find(std::begin(OLDER_VERSIONS), std::end(OLDER_VERSIONS), asked);
		Message message = result_of(request.id, false, options_.version);
		// For a version that it does not know, a server names its newest, and the client decides.
		remote::add_text(message.draft, message.body, "protocolVersion", known == std::end(OLDER_VERSIONS) ? OLDER_VERSIONS[0] : *known);
		add_capabilities(message);
		add_server_info(message, message.body, "serverInfo", options_.version);
		remote::add_text(message.draft, message.body, "instructions", options_.instructions);
		write(message.line());
	} else if (request.method == "ping" && !request.is_modern) {
		write(Message(request.id, "result").line());
	} else {
		write(error_line(request.id, UNKNOWN_METHOD, "Unknown method: " + std::string(request.method)));
	}
}

void McpServer::call_tool(const Request &request, JsonDocument document) {
	const std::string name(request.parameters.text("name").value_or(""));
	yyjson_val *definition = nullptr;
	std::size_t index = 0;
	std::size_t count = 0;
	yyjson_val *tool = nullptr;
	yyjson_arr_foreach(yyjson_doc_get_root(tools_.get()), index, count, tool) {
		if (JsonObject(tool).text("name") == name) {
			definition = tool;
			break;
		}
	}
	if (definition == nullptr) {
		write(error_line(request.id, INVALID_PARAMETERS, "Unknown tool: " + name));
		return;
	}
	yyjson_val *arguments = yyjson_obj_get(request.parameters_value, "arguments");
	JsonDocument none;
	if (arguments == nullptr) {
		none = remote::read_json("{}");
		arguments = yyjson_doc_get_root(none.get());
	}
	const auto with_help = [this](ToolAnswer answer, const std::string &tool_name, yyjson_val *given) {
		return options_.with_help ? options_.with_help(std::move(answer), tool_name, JsonObject(given)) : answer;
	};
	if (const std::string fault = schema_fault(yyjson_obj_get(definition, "inputSchema"), arguments); !fault.empty()) {
		write(tool_line(request.id, request.is_modern, options_.version, with_help({ "bad_value: " + fault, true }, name, arguments)));
		return;
	}
	const std::lock_guard lock(mutex_);
	if (calls_.contains(request.id)) {
		options_.write(error_line(request.id, INVALID_REQUEST, "A request with this `id` is under way."));
		return;
	}
	if (calls_.size() + ended_.size() >= MOST_CALLS) {
		options_.write(tool_line(request.id, request.is_modern, options_.version,
				with_help({ "busy: " + std::to_string(MOST_CALLS) + " calls are under way. Wait for one of them.", true }, name, arguments)));
		return;
	}
	Call call;
	call.interest = std::make_shared<Interest>();
	call.is_over = std::make_shared<std::atomic<bool>>(false);
	// The thread owns the documents that its arguments are in.
	call.thread = std::thread([this, with_help, name, arguments, id = request.id, is_modern = request.is_modern, interest = call.interest, is_over = call.is_over,
									  owned = std::move(document), owned_none = std::move(none)] {
		const ToolAnswer result = with_help(options_.run(name, JsonObject(arguments), *interest), name, arguments);
		finish(id, *interest, tool_line(id, is_modern, options_.version, result));
		*is_over = true;
	});
	calls_.emplace(request.id, std::move(call));
}

void McpServer::cancel(const JsonObject &parameters) {
	const std::optional<std::string_view> text = parameters.text("requestId");
	const std::optional<std::int64_t> number = parameters.number("requestId");
	std::string id;
	if (text.has_value()) {
		JsonDraft draft;
		draft.reset(yyjson_mut_doc_new(nullptr));
		yyjson_mut_doc_set_root(draft.get(), yyjson_mut_strn(draft.get(), text->data(), text->size()));
		id = remote::written(draft);
	} else if (number.has_value()) {
		id = std::to_string(*number);
	}
	const std::lock_guard lock(mutex_);
	const auto call = calls_.find(id);
	if (call != calls_.end()) {
		call->second.interest->end();
		// Its id is free from here on, and its thread ends on its own.
		ended_.push_back(std::move(call->second));
		calls_.erase(call);
	}
}

void McpServer::finish(const std::string &id, const Interest &interest, const std::string &line) {
	const std::lock_guard lock(mutex_);
	// Under the lock that `cancel` takes, so nothing goes out for a call that was cancelled.
	if (interest.has_ended()) {
		return;
	}
	const auto call = calls_.find(id);
	ended_.push_back(std::move(call->second));
	calls_.erase(call);
	options_.write(line);
}

void McpServer::write(const std::string &line) {
	const std::lock_guard lock(mutex_);
	options_.write(line);
}

void McpServer::drop_ended() {
	const std::lock_guard lock(mutex_);
	std::erase_if(ended_, [](Call &call) {
		const bool is_over = *call.is_over;
		if (is_over) {
			// Its thread has nothing left to do, so this does not wait.
			call.thread.join();
		}
		return is_over;
	});
}

} // namespace gubbins::pitwall
