#include "pitwall/log_file.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <utility>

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
		if (next.starts_with("-- END OF")) {
			break;
		}
	}
	return entry;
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
	std::int64_t redacted = 0;
	const auto clean = [&](std::string &part) {
		logic::Redaction done = redactor.redact(part);
		redacted += static_cast<std::int64_t>(done.total());
		part = std::move(done.text);
	};
	std::string output;
	const auto add_output = [&] {
		clean(output);
		for (std::string_view lines = output; !lines.empty();) {
			LogEntry entry;
			entry.text = std::string(take_line(lines));
			if (!entry.text.empty()) {
				ring.add(std::move(entry));
			}
		}
		output.clear();
	};
	while (!text.empty()) {
		const std::string_view line = take_line(text);
		const Prefix *prefix = prefix_of(line);
		if (prefix == nullptr && !starts_crash(line)) {
			if (filter.takes(LogKind::OUTPUT)) {
				output += std::string(line) + "\n";
			}
			continue;
		}
		add_output();
		LogEntry entry = prefix != nullptr ? take_error(*prefix, line, text) : take_crash(line, text);
		if (!entry.text.empty() && filter.takes(entry.kind)) {
			clean(entry.text);
			clean(entry.stack);
			ring.add(std::move(entry));
		}
	}
	add_output();
	return redacted;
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
