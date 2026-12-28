#include "pitwall/log_file.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <utility>

#include "core/logic/letters.h"
#include "modules/remote/logic/path_text.h"
#include "modules/remote/logic/valid_text.h"

namespace gubbins::pitwall {

namespace {

using remote::LogEntry;
using remote::LogKind;
using remote::path_of;

/// The link prints the game's id as the library loads, so it is near the start of a log.
constexpr std::size_t HEAD_BYTES = std::size_t{ 256 } << 10;
/// The most lines between the first line of an error and its place.
constexpr int MOST_MESSAGE_LINES = 64;
constexpr std::size_t PLACE_INDENT = 3;

struct Prefix {
	std::string_view text;
	LogKind kind;
};
/// What the engine writes before an error's text (`Logger::log_error`).
constexpr Prefix PREFIXES[] = {
	{ "ERROR: ", LogKind::ENGINE_ERROR },
	{ "WARNING: ", LogKind::WARNING },
	{ "SCRIPT ERROR: ", LogKind::SCRIPT_ERROR },
	{ "SHADER ERROR: ", LogKind::SHADER_ERROR },
};

/// Up to `most` bytes of the start or the end of a file. `is_cut` says whether it has more.
std::optional<std::string> read_part(const std::filesystem::path &path, std::size_t most, bool from_end, bool &is_cut) {
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	if (!file) {
		return std::nullopt;
	}
	const std::streamoff size = file.tellg();
	const std::streamoff part = std::min(size, static_cast<std::streamoff>(most));
	is_cut = part < size;
	file.seekg(from_end ? size - part : 0);
	std::string text(static_cast<std::size_t>(part), '\0');
	file.read(text.data(), part);
	text.resize(static_cast<std::size_t>(std::max<std::streamsize>(file.gcount(), 0)));
	return text;
}

/// Takes the first line, without its end, off the front of `text`.
std::string_view take_line(std::string_view &text) {
	std::string_view line = text.substr(0, text.find('\n'));
	text.remove_prefix(std::min(text.size(), line.size() + 1));
	if (line.ends_with('\r')) {
		line.remove_suffix(1);
	}
	return line;
}

const Prefix *prefix_of(std::string_view line) {
	const auto found = std::find_if(std::begin(PREFIXES), std::end(PREFIXES), [line](const Prefix &one) { return line.starts_with(one.text); });
	return found == std::end(PREFIXES) ? nullptr : found;
}

bool is_indented(std::string_view line) {
	const std::size_t indent = line.find_first_not_of(' ');
	return indent != std::string_view::npos && indent >= PLACE_INDENT;
}

/// Whether the line belongs to the stack of the error before it: the title of a backtrace, or a frame of one.
bool is_stack(std::string_view line) {
	if (!is_indented(line)) {
		return false;
	}
	line.remove_prefix(line.find_first_not_of(' '));
	return line.starts_with('[') || line.find(" backtrace (") != std::string_view::npos;
}

bool is_place(std::string_view line) {
	return is_indented(line) && line.substr(line.find_first_not_of(' ')).starts_with("at: ");
}

bool starts_crash(std::string_view line) {
	return line.starts_with("CrashHandlerException: ") || line.starts_with("handle_crash: ");
}

void add_line(std::string &text, std::string_view line) {
	text += (text.empty() ? "" : "\n") + std::string(line);
}

/// The entry whose first line is `line`. Takes the rest of it off the front of `text`.
LogEntry take_error(const Prefix &prefix, std::string_view line, std::string_view &text) {
	LogEntry entry;
	entry.kind = prefix.kind;
	entry.text = std::string(line.substr(prefix.text.size()));
	// A message of several lines goes on to the place of the error. Without a place near, it has one line.
	std::string_view rest = text;
	std::string message;
	for (int count = 0; count < MOST_MESSAGE_LINES && !rest.empty(); ++count) {
		const std::string_view next = take_line(rest);
		if (prefix_of(next) != nullptr) {
			break;
		}
		message += "\n" + std::string(next);
		if (is_place(next)) {
			entry.text += message;
			text = rest;
			break;
		}
	}
	while (!text.empty()) {
		rest = text;
		const std::string_view next = take_line(rest);
		if (!is_stack(next)) {
			break;
		}
		add_line(entry.stack, next);
		text = rest;
	}
	return entry;
}

LogEntry take_crash(std::string_view line, std::string_view &text) {
	LogEntry entry;
	entry.kind = LogKind::ENGINE_ERROR;
	entry.text = std::string(line);
	while (!text.empty()) {
		const std::string_view next = take_line(text);
		if (next.starts_with("====")) {
			break;
		}
		add_line(entry.stack, next);
		if (!next.starts_with("-- END OF")) {
			continue;
		}
		// A line of signs, and then the stack of the scripts, which says more than the engine's.
		std::string_view rest = text;
		if (!take_line(rest).starts_with("====") || take_line(rest).find(" backtrace (") == std::string_view::npos) {
			break;
		}
		take_line(text);
	}
	return entry;
}

/// Whether the engine wrote `line` under the first line of an error of the kind `prefix`: `   at: function (file:12)`. Its
/// file has three spaces before it, and its output as many as the kind has letters.
bool is_engine_place(std::string_view line, const Prefix &prefix) {
	const std::size_t indent = std::min(line.find_first_not_of(' '), line.size());
	if ((indent != PLACE_INDENT && indent != prefix.text.size() - std::string_view("at: ").size()) || !line.substr(indent).starts_with("at: ") || !line.ends_with(')')) {
		return false;
	}
	line.remove_suffix(1);
	const std::size_t colon = line.rfind(':');
	const std::string_view number = line.substr(std::min(colon, line.size() - 1) + 1);
	return colon != std::string_view::npos && line.substr(0, colon).find(" (") != std::string_view::npos && !number.empty() &&
			std::all_of(number.begin(), number.end(), logic::is_digit);
}

/// Whether the engine reports a crash at `line`, by the line itself and the one after it.
bool is_engine_crash(std::string_view line, std::string_view next) {
	constexpr std::string_view CRASHED = ": Program crashed";
	const std::string_view end = line.substr(std::min(line.find(CRASHED), line.size()));
	return starts_crash(line) && (end == CRASHED || end.starts_with(": Program crashed with signal ")) && next.starts_with("Engine version: ");
}

/// Whether a line may go on with what the lines before it began.
bool may_go_on(std::string_view line) {
	return line.empty() || std::string_view(" \t]})\"'").find(line.front()) != std::string_view::npos;
}

/// Whether the log is of the game `id`.
bool is_log_of(const std::filesystem::path &path, const std::string &id) {
	bool is_cut = false;
	const std::optional<std::string> head = read_part(path, HEAD_BYTES, false, is_cut);
	return head.has_value() && head->find(" " + id + ".") != std::string::npos;
}

/// Writes the file anew with only its last `kept_bytes`. The game writes at the end of the file, wherever that is, so it
/// goes on after them. What it writes during this moment may be lost.
void keep_file_end(const std::filesystem::path &path, std::size_t kept_bytes) {
	bool is_cut = false;
	const std::optional<std::string> kept = read_part(path, kept_bytes, true, is_cut);
	std::error_code error;
	if (kept.has_value()) {
		std::filesystem::resize_file(path, 0, error);
	}
	if (kept.has_value() && !error) {
		// One zero says that something was before it, as the zeros of a freed start do.
		std::ofstream(path, std::ios::binary | std::ios::app) << '\0' << *kept;
	}
}

} // namespace

logic::TextEntries log_file_entries(std::string_view text) {
	logic::TextEntries entries;
	std::string entry;
	const auto end_entry = [&] {
		if (entry.empty()) {
			return;
		}
		// The line end is no part of it, so what comes next stays on a line of its own.
		entries.add(std::string_view(entry).substr(0, entry.size() - 1));
		entries.add("\n");
		entry.clear();
	};
	while (!text.empty()) {
		const std::string_view line = take_line(text);
		std::string_view rest = text;
		const std::string_view next = take_line(rest);
		const Prefix *prefix = prefix_of(line);
		const bool is_error = prefix != nullptr && is_engine_place(next, *prefix);
		if (is_error || is_engine_crash(line, next)) {
			end_entry();
		}
		entry += std::string(line) + "\n";
		if (is_error) {
			end_entry();
		}
	}
	end_entry();
	return entries;
}

std::optional<FileEnd> read_file_end(const std::string &path, std::size_t most_bytes) {
	FileEnd end;
	std::optional<std::string> text = read_part(path_of(path), most_bytes, true, end.is_cut);
	if (!text.has_value()) {
		return std::nullopt;
	}
	// What `cut_output` freed reads as zeros.
	if (const std::size_t freed = std::min(text->find_first_not_of('\0'), text->size()); freed > 0) {
		text->erase(0, freed);
		end.is_cut = true;
	}
	if (end.is_cut) {
		// The rest of a line may begin inside a private value. Without a line end, all of it is such a rest.
		const std::size_t line_end = text->find('\n');
		text->erase(0, line_end == std::string::npos ? line_end : line_end + 1);
		// So may the next ones, where they are the rest of a list or of a key.
		constexpr std::string_view KEY_ENDS = "-----END ";
		if (const std::size_t key_end = text->find(KEY_ENDS); key_end < text->find("-----BEGIN ")) {
			text->erase(0, std::min(text->find('\n', key_end), text->size() - 1) + 1);
		}
		std::string_view rest = *text;
		while (!rest.empty() && may_go_on(rest.substr(0, rest.find('\n')))) {
			take_line(rest);
		}
		text->erase(0, text->size() - rest.size());
	}
	end.text = remote::valid_text(std::move(*text));
	return end;
}

std::int64_t read_log(std::string_view text, const remote::LogFilter &filter, remote::LogRing &ring, const logic::Redactor &redactor) {
	const logic::Redaction clean = redactor.redact_each(log_file_entries(text));
	for (std::string_view rest = clean.text; !rest.empty();) {
		const std::string_view line = take_line(rest);
		LogEntry entry;
		if (const Prefix *prefix = prefix_of(line)) {
			entry = take_error(*prefix, line, rest);
		} else if (starts_crash(line)) {
			entry = take_crash(line, rest);
		} else {
			entry.text = std::string(line);
		}
		if (!entry.text.empty() && filter.takes(entry.kind)) {
			ring.add(std::move(entry));
		}
	}
	return static_cast<std::int64_t>(clean.total());
}

void cut_output(const std::string &path, std::uint64_t most_bytes, std::size_t kept_bytes, std::uint64_t &cut, bool (*free_start)(const std::string &, std::uint64_t)) {
	std::error_code error;
	const std::uintmax_t size = std::filesystem::file_size(path_of(path), error);
	if (error || size <= cut + most_bytes || size <= kept_bytes) {
		return;
	}
	const std::uint64_t start = size - kept_bytes;
	if (free_start(path, start)) {
		cut = start;
	} else {
		keep_file_end(path_of(path), kept_bytes);
		cut = 0;
	}
}

std::optional<FileEnd> ended_log(const remote::Session &session, const std::string &output) {
	if (!output.empty()) {
		if (std::optional<FileEnd> end = read_file_end(output, MOST_LOG_BYTES)) {
			return end;
		}
	}
	if (session.log_file.empty()) {
		return std::nullopt;
	}
	const std::filesystem::path file = path_of(session.log_file);
	std::filesystem::path found;
	if (is_log_of(file, session.id)) {
		found = file;
	} else {
		std::error_code error;
		std::filesystem::directory_iterator entry(file.parent_path(), error);
		for (; !error && entry != std::filesystem::directory_iterator() && found.empty(); entry.increment(error)) {
			const std::filesystem::path &other = entry->path();
			if (other != file && other.extension() == file.extension() && other.stem().native().starts_with(file.stem().native()) &&
					is_log_of(other, session.id)) {
				found = other;
			}
		}
	}
	if (found.empty()) {
		return std::nullopt;
	}
	return read_file_end(remote::text_of(found), MOST_LOG_BYTES);
}

} // namespace gubbins::pitwall
