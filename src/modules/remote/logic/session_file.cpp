#include "modules/remote/logic/session_file.h"

#include <algorithm>
#include <filesystem>
#include <system_error>
#include <utility>

#include "modules/remote/logic/folder_files.h"
#include "modules/remote/logic/json.h"
#include "modules/remote/logic/path_text.h"
#include "modules/remote/platform/system.h"

namespace gubbins::remote {

namespace {

constexpr std::string_view EXTENSION = ".json";
constexpr std::size_t MOST_FILE_BYTES = std::size_t{ 64 } << 10;
constexpr std::size_t MOST_STEM = 24;
constexpr std::size_t ID_DIGITS = 4;

std::string file_of(const std::string &folder, const std::string &id) {
	return folder + "/" + id + std::string(EXTENSION);
}

/// The session whose file is `path`. A file under another name than its session's is not one: its id could not be
/// trusted to name it.
std::optional<Session> session_at(const std::filesystem::path &path) {
	if (path.extension() != EXTENSION) {
		return std::nullopt;
	}
	const std::optional<std::string> text = read_file(text_of(path), MOST_FILE_BYTES);
	std::optional<Session> session = text.has_value() ? read_session(*text) : std::nullopt;
	return session.has_value() && session->id == text_of(path.stem()) ? std::move(session) : std::nullopt;
}

/// At most `most_bytes` of `text`, and never a part of a letter.
std::string_view begin_of(std::string_view text, std::size_t most_bytes) {
	if (text.size() <= most_bytes) {
		return text;
	}
	constexpr unsigned LETTER_BITS = 0xC0U;
	constexpr unsigned GOES_ON = 0x80U;
	while (most_bytes > 0 && (static_cast<unsigned char>(text[most_bytes]) & LETTER_BITS) == GOES_ON) {
		--most_bytes;
	}
	return text.substr(0, most_bytes);
}

void sort_newest_first(std::vector<Session> &sessions) {
	std::sort(sessions.begin(), sessions.end(), [](const Session &left, const Session &right) {
		return left.opened != right.opened ? left.opened > right.opened : left.id < right.id;
	});
}

} // namespace

std::string session_id(std::string_view stem, std::string_view random) {
	std::string id;
	for (const char character : stem) {
		if (id.size() == MOST_STEM) {
			break;
		}
		if ((character >= 'a' && character <= 'z') || (character >= '0' && character <= '9')) {
			id.push_back(character);
		} else if (character >= 'A' && character <= 'Z') {
			id.push_back(static_cast<char>(character - 'A' + 'a'));
		} else if (!id.empty() && id.back() != '-') {
			id.push_back('-');
		}
	}
	while (!id.empty() && id.back() == '-') {
		id.pop_back();
	}
	return (id.empty() ? "game" : id) + "-" + std::string(random.substr(0, ID_DIGITS));
}

std::string log_file_argument(const std::vector<std::string> &arguments) {
	std::string file;
	for (std::size_t index = 0; index + 1 < arguments.size(); ++index) {
		if (arguments[index] == "--" || arguments[index] == "++") {
			break;
		}
		if (arguments[index] == "--log-file") {
			file = arguments[++index];
		}
	}
	return file;
}

std::string session_text(const Session &session) {
	JsonDraft draft;
	yyjson_mut_val *root = start_object(draft);
	add_text(draft, root, "id", session.id);
	yyjson_mut_obj_add_int(draft.get(), root, "process_id", session.process_id);
	yyjson_mut_obj_add_uint(draft.get(), root, "process_start", session.process_start);
	add_text(draft, root, "address", session.address);
	add_text(draft, root, "token", session.token);
	add_text(draft, root, "project", session.project);
	add_text(draft, root, "name", session.name);
	add_text(draft, root, "scene", session.scene);
	add_text(draft, root, "version", session.version);
	add_text(draft, root, "log_file", session.log_file);
	add_text(draft, root, "user_folder", session.user_folder);
	add_text(draft, root, "starter", session.starter);
	yyjson_mut_obj_add_int(draft.get(), root, "opened", session.opened);
	yyjson_mut_obj_add_int(draft.get(), root, "ended", session.ended);
	yyjson_mut_val *verdicts = yyjson_mut_obj_add_arr(draft.get(), root, "verdicts");
	std::size_t room = MOST_VERDICTS_BYTES;
	for (const RunVerdict &verdict : session.verdicts) {
		const std::string_view begin = begin_of(verdict.text, std::min(room, MOST_VERDICT_BYTES));
		room -= begin.size();
		yyjson_mut_val *one = yyjson_mut_arr_add_obj(draft.get(), verdicts);
		add_text(draft, one, "client", verdict.client);
		add_text(draft, one, "watch", verdict.watch);
		const std::string text = std::string(begin) + (begin.size() < verdict.text.size() ? " [the rest is cut]" : "");
		yyjson_mut_obj_add_strncpy(draft.get(), one, "text", text.data(), text.size());
	}
	return written(draft);
}

std::optional<Session> read_session(std::string_view text) {
	const JsonDocument document = read_json(text);
	const JsonObject root(yyjson_doc_get_root(document.get()));
	const std::optional<std::string_view> id = root.text("id");
	const std::optional<std::int64_t> process_id = root.number("process_id");
	yyjson_val *start = yyjson_obj_get(yyjson_doc_get_root(document.get()), "process_start");
	if (!id.has_value() || id->empty() || !process_id.has_value() || !yyjson_is_uint(start)) {
		return std::nullopt;
	}
	const auto text_at = [&root](const char *name) { return std::string(root.text(name).value_or(std::string_view())); };
	Session session;
	session.id = std::string(*id);
	session.process_id = *process_id;
	session.process_start = yyjson_get_uint(start);
	session.address = text_at("address");
	session.token = text_at("token");
	session.project = text_at("project");
	session.name = text_at("name");
	session.scene = text_at("scene");
	session.version = text_at("version");
	session.log_file = text_at("log_file");
	session.user_folder = text_at("user_folder");
	session.starter = text_at("starter");
	session.opened = root.number("opened").value_or(0);
	session.ended = root.number("ended").value_or(0);
	for (const JsonObject &verdict : root.objects("verdicts")) {
		const auto part = [&verdict](const char *name) { return std::string(verdict.text(name).value_or(std::string_view())); };
		session.verdicts.push_back({ part("client"), part("watch"), part("text") });
	}
	return session;
}

bool write_session(const std::string &folder, const Session &session) {
	return write_private_file(file_of(folder, session.id), session_text(session));
}

bool has_session(const std::string &folder, const std::string &id) {
	std::error_code error;
	return std::filesystem::exists(path_of(file_of(folder, id)), error);
}

std::vector<Session> list_sessions(const std::string &folder) {
	std::vector<Session> sessions;
	for (const std::filesystem::path &path : files_in(folder)) {
		if (std::optional<Session> session = session_at(path)) {
			sessions.push_back(std::move(*session));
		}
	}
	sort_newest_first(sessions);
	return sessions;
}

bool still_runs(const Session &session) {
	return session.ended == 0 && process_start(session.process_id) == session.process_start;
}

bool end_session(const std::string &folder, Session session, std::int64_t now) {
	session.token.clear();
	session.ended = now;
	return write_session(folder, session);
}

std::vector<Session> tidy_sessions(const std::string &folder, const std::string &socket_folder, std::int64_t now) {
	std::vector<Session> sessions;
	for (const std::filesystem::path &path : files_in(folder)) {
		std::optional<Session> session = session_at(path);
		std::error_code ignored;
		if (!session.has_value()) {
			// It may be a draft that another game writes now.
			if (age_s(path) > KEEP_ENDED_S) {
				std::filesystem::remove(path, ignored);
			}
			continue;
		}
		if (session->ended != 0 && now - session->ended > KEEP_ENDED_S) {
			std::filesystem::remove(path, ignored);
			continue;
		}
		if (session->ended == 0 && !still_runs(*session)) {
			remove_dead_socket(socket_folder, session->address);
			end_session(folder, *session, now);
			session->token.clear();
			session->ended = now;
		}
		sessions.push_back(std::move(*session));
	}
	sort_newest_first(sessions);
	return sessions;
}

} // namespace gubbins::remote
