#include "modules/remote/logic/log_ring.h"

#include <algorithm>
#include <utility>

namespace gubbins::remote {

namespace {

std::size_t size_of(const LogEntry &entry) {
	return sizeof(LogEntry) + entry.text.size() + entry.stack.size();
}

/// What is read past the cut, so that a private value which begins before it is known.
constexpr std::size_t READ_PAST_CUT = 1'024;

/// Takes the end from `text` where it has more than `most` bytes, never inside a character.
void shorten(std::string &text, std::size_t most) {
	if (text.size() <= most) {
		return;
	}
	std::size_t end = most;
	while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) {
		--end;
	}
	text.resize(end);
}

} // namespace

bool starts_crash(std::string_view line) {
	return line.starts_with("CrashHandlerException: ") || line.starts_with("handle_crash: ");
}

const char *log_kind_name(LogKind kind) {
	switch (kind) {
		case LogKind::OUTPUT:
			return "output";
		case LogKind::WARNING:
			return "warning";
		case LogKind::ENGINE_ERROR:
			return "error";
		case LogKind::SCRIPT_ERROR:
			return "script error";
		case LogKind::SHADER_ERROR:
			return "shader error";
	}
	return "";
}

std::optional<LogFilter> log_filter(const std::vector<std::string_view> &words) {
	if (words.empty()) {
		return LogFilter();
	}
	LogFilter filter{ false, false, false };
	for (const std::string_view word : words) {
		if (word == "error") {
			filter.errors = true;
		} else if (word == "warning") {
			filter.warnings = true;
		} else if (word == "output") {
			filter.output = true;
		} else {
			return std::nullopt;
		}
	}
	return filter;
}

std::int64_t LogRing::cut(std::string &text, std::size_t &whole) const {
	std::int64_t redacted = 0;
	if (text.size() <= MOST_TEXT) {
		return redacted;
	}
	whole = text.size();
	if (clean_) {
		shorten(text, MOST_TEXT + READ_PAST_CUT);
		logic::Redaction clean = clean_(text, text.size() - std::min(text.size(), MOST_TEXT));
		redacted = static_cast<std::int64_t>(clean.total());
		text = std::move(clean.text);
	}
	// The marks of private values may be longer than the values.
	shorten(text, MOST_TEXT);
	return redacted;
}

void LogRing::add(LogEntry entry) {
	// No message may end its entry early.
	std::replace(entry.text.begin(), entry.text.end(), LOG_SEPARATOR.back(), ' ');
	std::replace(entry.stack.begin(), entry.stack.end(), LOG_SEPARATOR.back(), ' ');
	entry.redacted = cut(entry.text, entry.whole_text) + cut(entry.stack, entry.whole_stack);
	const std::lock_guard lock(mutex_);
	entry.first = entry.last = ++last_number_;
	last_came_ = std::chrono::steady_clock::now();
	if (entry.kind == LogKind::WARNING) {
		++counts_.warnings;
	} else if (entry.kind != LogKind::OUTPUT) {
		++counts_.errors;
	}
	if (entry.on_main_thread) {
		main_ends_with_script_error_ = entry.kind == LogKind::SCRIPT_ERROR;
		// The rest of the report comes as messages of its own.
		main_crashed_ = main_crashed_ || (entry.kind == LogKind::ENGINE_ERROR && starts_crash(entry.text));
	}
	if (!entries_.empty() && entries_.back().is_same(entry)) {
		entries_.back().last = last_number_;
		return;
	}
	bytes_ += size_of(entry);
	entries_.push_back(std::move(entry));
	while (entries_.size() > MOST_ENTRIES || bytes_ > MOST_BYTES) {
		bytes_ -= size_of(entries_.front());
		entries_.pop_front();
	}
}

LogPage LogRing::read(std::int64_t after, std::size_t most_bytes, const LogFilter &filter) const {
	const std::lock_guard lock(mutex_);
	LogPage page;
	page.next = std::max(after, last_number_);
	const std::int64_t oldest = entries_.empty() ? last_number_ + 1 : entries_.front().first;
	page.lost = std::max<std::int64_t>(0, oldest - std::max<std::int64_t>(after, 0) - 1);
	std::size_t bytes = 0;
	const auto from = std::partition_point(
			entries_.begin(), entries_.end(), [after](const LogEntry &entry) { return entry.last <= after; });
	for (auto entry = from; entry != entries_.end(); ++entry) {
		if (!filter.takes(entry->kind)) {
			continue;
		}
		const std::size_t size = entry->text.size() + entry->stack.size();
		if (!page.entries.empty() && bytes + size > most_bytes) {
			page.has_more = true;
			page.next = page.entries.back().last;
			break;
		}
		bytes += size;
		page.redacted += entry->redacted;
		page.entries.push_back(*entry);
	}
	return page;
}

LogRing::Counts LogRing::counts() const {
	const std::lock_guard lock(mutex_);
	Counts counts = counts_;
	counts.last = last_number_;
	return counts;
}

std::optional<std::chrono::milliseconds> LogRing::silence() const {
	const std::lock_guard lock(mutex_);
	if (last_number_ == 0) {
		return std::nullopt;
	}
	return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - last_came_);
}

bool LogRing::ends_with_main_script_error() const {
	const std::lock_guard lock(mutex_);
	return main_ends_with_script_error_;
}

bool LogRing::main_crashed() const {
	const std::lock_guard lock(mutex_);
	return main_crashed_;
}

void LogRing::main_goes_on() {
	const std::lock_guard lock(mutex_);
	main_ends_with_script_error_ = false;
	main_crashed_ = false;
}

namespace {

/// Adds one text of a message, and says where it was cut.
void add_text(logic::TextEntries &entries, std::string_view text, std::size_t whole) {
	entries.add(text);
	if (whole > 0) {
		entries.add("... (cut, " + std::to_string(whole) + " bytes in all)");
	}
}

void add_message(logic::TextEntries &entries, const LogEntry &entry) {
	std::string head = "#" + std::to_string(entry.last) + " " + log_kind_name(entry.kind);
	if (entry.count() > 1) {
		head += " (" + std::to_string(entry.count()) + " times)";
	}
	if (!entry.on_main_thread) {
		head += " (other thread)";
	}
	entries.add(head + ": ");
	add_text(entries, entry.text, entry.whole_text);
	if (!entry.stack.empty()) {
		entries.add("\n");
		add_text(entries, entry.stack, entry.whole_stack);
	}
}

} // namespace

std::string log_text(const LogEntry &entry) {
	logic::TextEntries entries;
	add_message(entries, entry);
	return std::move(entries.text);
}

logic::TextEntries log_entries(const LogPage &page) {
	logic::TextEntries entries;
	for (const LogEntry &entry : page.entries) {
		if (!entries.text.empty()) {
			entries.add(LOG_SEPARATOR);
		}
		add_message(entries, entry);
	}
	return entries;
}

} // namespace gubbins::remote
