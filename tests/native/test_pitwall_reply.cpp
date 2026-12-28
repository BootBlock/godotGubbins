// Pins how a long answer is cut into pages. The regressions each catches: a line lost or given twice at a page's edge, a
// character cut in two, a page that is longer than asked, a cursor that works for ever or that names another place, and
// copies that fill the memory.
#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <string>
#include <string_view>

#include "pitwall/reply.h"

using namespace gubbins::pitwall;

namespace {

struct Read {
	std::string body;
	int pages = 0;
	std::size_t longest = 0;
};

std::string cursor_in(const std::string &text) {
	const std::string head = text.substr(0, text.find('\n'));
	const std::size_t at = head.find("next=");
	return at == std::string::npos ? std::string() : head.substr(at + 5, head.find('.', at) - at - 5);
}

/// Reads all pages. A page that ends with a line gives it without its line end, which is added again.
Read read_all(Pages &pages, const std::string &body, std::size_t most, bool lines) {
	Read read;
	ToolAnswer answer = pages.first({ "game: running.", body }, most);
	for (;;) {
		REQUIRE_FALSE(answer.is_error);
		++read.pages;
		read.longest = std::max(read.longest, answer.text.size());
		CHECK(answer.text.starts_with("game: running."));
		const std::string cursor = cursor_in(answer.text);
		read.body += answer.text.substr(answer.text.find('\n') + 1);
		if (cursor.empty()) {
			return read;
		}
		read.body += lines ? "\n" : "";
		answer = pages.next(cursor, most);
	}
}

} // namespace

TEST_CASE("a short answer is one page and says nothing of pages") {
	Pages pages;
	CHECK(pages.first({ "head.", "a\nb" }, 500).text == "head.\na\nb");
	CHECK(pages.first({ "head.", "" }, 500).text == "head.");
}

TEST_CASE("the pages of an answer have every line once, whatever their size") {
	Pages pages;
	std::string body;
	for (int line = 0; line < 400; ++line) {
		body += (line == 0 ? "" : "\n") + std::to_string(line) + std::string(static_cast<std::size_t>(line % 37), 'x');
	}
	for (const std::size_t most : { std::size_t{ 500 }, std::size_t{ 501 }, std::size_t{ 777 }, std::size_t{ 3'000 } }) {
		CAPTURE(most);
		const Read read = read_all(pages, body, most, true);
		CHECK(read.body == body);
		CHECK(read.longest <= most);
		CHECK(read.pages > 2);
	}
}

TEST_CASE("the first line says which lines a page has") {
	Pages pages;
	std::string body = "1";
	for (int line = 2; line <= 300; ++line) {
		body += "\n" + std::to_string(line);
	}
	const std::string first = pages.first({ "head.", body }, 500).text;
	const std::string last_line = first.substr(first.rfind('\n') + 1);
	CHECK(first.starts_with("head. Lines 1-" + last_line + " of 300, next="));
	const std::string second = pages.next(cursor_in(first), 500).text;
	CHECK(second.starts_with("head. Lines " + std::to_string(std::stoi(last_line) + 1) + "-"));
}

TEST_CASE("a line longer than a page is cut between characters") {
	Pages pages;
	std::string body;
	for (int count = 0; count < 2'000; ++count) {
		body += "a\xE2\x82\xAC";
	}
	const Read read = read_all(pages, body, 600, false);
	CHECK(read.body == body);
	// A character of three bytes counts as one.
	CHECK(read.pages < 9);
}

TEST_CASE("a cursor ends a minute after its last use, and a wrong one is refused") {
	Pages::Clock::time_point now{};
	Pages pages([&now] { return now; });
	const std::string cursor = cursor_in(pages.first({ "head.", std::string(3'000, 'x') }, 500).text);
	REQUIRE_FALSE(cursor.empty());
	now += std::chrono::seconds(59);
	CHECK_FALSE(pages.next(cursor, 500).is_error);
	now += std::chrono::seconds(59);
	CHECK_FALSE(pages.next(cursor, 500).is_error);
	for (const std::string &wrong : { std::string(), std::string("-"), cursor.substr(0, 6), cursor + "x", cursor.substr(0, 7) + "3000", "zzzzzz" + cursor.substr(6) }) {
		CAPTURE(wrong);
		CHECK(pages.next(wrong, 500).text.starts_with("cursor_expired: "));
	}
	now += std::chrono::seconds(60);
	CHECK(pages.next(cursor, 500).is_error);
}

TEST_CASE("many long answers do not fill the memory, and the newest stays") {
	Pages pages;
	const std::string oldest = cursor_in(pages.first({ "head.", std::string(Pages::MOST_BYTES / 2, 'x') }, 500).text);
	const std::string middle = cursor_in(pages.first({ "head.", std::string(Pages::MOST_BYTES / 2, 'x') }, 500).text);
	CHECK_FALSE(pages.next(oldest, 500).is_error);
	const std::string newest = cursor_in(pages.first({ "head.", std::string(Pages::MOST_BYTES * 2, 'x') }, 500).text);
	CHECK(pages.next(oldest, 500).is_error);
	CHECK(pages.next(middle, 500).is_error);
	CHECK_FALSE(pages.next(newest, 500).is_error);
}
