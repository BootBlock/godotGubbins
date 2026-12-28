#include "pitwall/reply.h"

#include <algorithm>
#include <charconv>
#include <utility>

#include "modules/remote/platform/system.h"

namespace gubbins::pitwall {

namespace {

constexpr std::size_t CURSOR_ID = 6;
/// Room in the first line for the numbers of the lines and the cursor.
constexpr std::size_t PAGE_NOTE = 80;
/// A page has at least so much of the body, however long the first line is.
constexpr std::size_t LEAST_BODY = 200;

/// Whether the byte goes on with the character before it.
bool is_inside_character(char byte) {
	return (static_cast<unsigned char>(byte) & 0xC0) == 0x80;
}

std::size_t characters_of(std::string_view text) {
	return text.size() - static_cast<std::size_t>(std::count_if(text.begin(), text.end(), is_inside_character));
}

/// Where a page of at most `most` characters ends that starts at `start`: after its last whole line, or inside a line
/// that is longer than a page.
std::size_t page_end(std::string_view text, std::size_t start, std::size_t most) {
	std::size_t end = start;
	std::size_t line_end = start;
	for (std::size_t count = 0; end < text.size(); ++end) {
		if (!is_inside_character(text[end]) && ++count > most) {
			return line_end > start ? line_end : end;
		}
		if (text[end] == '\n') {
			line_end = end + 1;
		}
	}
	return end;
}

std::size_t line_ends(std::string_view text) {
	return static_cast<std::size_t>(std::count(text.begin(), text.end(), '\n'));
}

} // namespace

ToolAnswer refusal(std::string_view code, std::string_view text) {
	return { std::string(code) + ": " + std::string(text), true };
}

std::string Pages::page_of(const Copy &copy, std::size_t start, std::size_t most_characters, bool &has_more) {
	const std::string_view body = copy.reply.body;
	const std::size_t head = characters_of(copy.reply.head) + PAGE_NOTE;
	const std::size_t room = std::max(most_characters > head ? most_characters - head : 0, LEAST_BODY);
	const std::size_t end = page_end(body, start, room);
	has_more = end < body.size();
	std::string text = copy.reply.head;
	std::string_view page = body.substr(start, end - start);
	if (has_more || start > 0) {
		const std::size_t first_line = line_ends(body.substr(0, start)) + 1;
		if (page.ends_with('\n')) {
			page.remove_suffix(1);
		}
		text += " Lines " + std::to_string(first_line) + "-" + std::to_string(first_line + line_ends(page)) + " of " +
				std::to_string(copy.lines) + (has_more ? ", next=" + copy.id + "-" + std::to_string(end) : std::string()) + ".";
	}
	if (!page.empty()) {
		text += "\n";
		text += page;
	}
	return text;
}

ToolAnswer Pages::first(Reply reply, std::size_t most_characters) {
	Copy copy;
	copy.lines = line_ends(reply.body) + 1;
	copy.reply = std::move(reply);
	remote::TokenBytes bytes{};
	remote::random_bytes(bytes);
	copy.id = remote::token_text(bytes).substr(0, CURSOR_ID);
	bool has_more = false;
	std::string text = page_of(copy, 0, most_characters, has_more);
	if (has_more) {
		const std::lock_guard lock(mutex_);
		copy.until = now_() + KEPT;
		copies_.push_back(std::move(copy));
		forget_old();
	}
	return { std::move(text), false };
}

ToolAnswer Pages::next(std::string_view cursor, std::size_t most_characters) {
	const std::lock_guard lock(mutex_);
	forget_old();
	const std::size_t dash = cursor.find('-');
	const std::string_view id = cursor.substr(0, dash);
	const std::string_view place = dash == std::string_view::npos ? std::string_view() : cursor.substr(dash + 1);
	const auto copy = std::find_if(copies_.begin(), copies_.end(), [id](const Copy &one) { return one.id == id; });
	std::size_t start = 0;
	const auto [end, error] = std::from_chars(place.data(), place.data() + place.size(), start);
	if (copy == copies_.end() || place.empty() || error != std::errc() || end != place.data() + place.size() ||
			start >= copy->reply.body.size() || is_inside_character(copy->reply.body[start])) {
		return refusal(code::CURSOR_EXPIRED, "This cursor is unknown or older than " + std::to_string(KEPT.count()) + " s. Ask again without it.");
	}
	copy->until = now_() + KEPT;
	bool has_more = false;
	return { page_of(*copy, start, most_characters, has_more), false };
}

void Pages::forget_old() {
	const Clock::time_point now = now_();
	std::erase_if(copies_, [now](const Copy &copy) { return copy.until <= now; });
	std::size_t bytes = 0;
	for (const Copy &copy : copies_) {
		bytes += copy.reply.body.size();
	}
	while (bytes > MOST_BYTES && copies_.size() > 1) {
		bytes -= copies_.front().reply.body.size();
		copies_.erase(copies_.begin());
	}
}

} // namespace gubbins::pitwall
