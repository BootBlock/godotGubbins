#include "pitwall/guides.h"

#include <algorithm>
#include <utility>

#include "modules/remote/logic/message.h"

namespace gubbins::pitwall {

namespace {

constexpr std::string_view HEADER_LINE = "---\n";
constexpr std::string_view SECTION = "## ";
constexpr std::string_view FENCE = "```";
/// Of a longer guide, an agent first gets the start.
constexpr std::size_t MOST_AT_ONCE = 8'000;

struct Help {
	std::string_view code;
	HelpPlace place;
};
/// The codes whose cure does not depend on the tool.
constexpr Help HELP[] = {
	{ code::NO_GAME, { "connect", "" } },
	{ code::SEVERAL_GAMES, { "connect", "" } },
	{ code::START_FAILED, { "connect", "When a game does not start" } },
	{ code::GAME_ENDED, { "crash", "" } },
	{ code::CURSOR_EXPIRED, { "start", "Long answers" } },
	{ remote::code::TOO_LONG, { "start", "Long answers" } },
	{ remote::code::NO_PICTURE, { "picture", "" } },
	{ remote::code::NOT_ALLOWED, { "privacy", "" } },
	{ remote::code::NOT_ANSWERING, { "hang", "" } },
	{ remote::code::VERSION_DIFFERS, { "reference", "Set it up" } },
	{ remote::code::BUSY, { "reference", "Errors" } },
};

/// Where the next heading of a section begins at or after `from`, or the end. A line in an example is no heading.
std::size_t next_section(std::string_view text, std::size_t from) {
	bool in_example = false;
	for (std::size_t line = from; line < text.size(); line = std::min(text.find('\n', line), text.size() - 1) + 1) {
		const std::string_view rest = text.substr(line);
		if (rest.substr(0, std::min(rest.find_first_not_of(' '), rest.size()) + FENCE.size()).ends_with(FENCE)) {
			in_example = !in_example;
		} else if (!in_example && rest.starts_with(SECTION)) {
			return line;
		}
	}
	return text.size();
}

/// `heading` with neither case nor backticks.
std::string plain(std::string_view heading) {
	std::string kept;
	for (const char letter : heading) {
		if (letter != '`') {
			kept += letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
		}
	}
	return kept;
}

} // namespace

std::string_view guide_text(std::string_view topic) {
	const auto guide = std::find_if(GUIDES.begin(), GUIDES.end(), [topic](const Guide &one) { return one.topic == topic; });
	if (guide == GUIDES.end()) {
		return {};
	}
	std::string_view text = guide->text;
	if (text.starts_with(HEADER_LINE)) {
		text.remove_prefix(text.find(HEADER_LINE, HEADER_LINE.size()) + HEADER_LINE.size());
		text.remove_prefix(std::min(text.find_first_not_of('\n'), text.size()));
	}
	return text;
}

ToolAnswer guide_answer(std::string_view topic, std::string_view section) {
	const std::string_view text = guide_text(topic);
	std::size_t start = next_section(text, 0);
	if (section.empty()) {
		return { std::string(text.size() <= MOST_AT_ONCE ? text : text.substr(0, start)) + (text.size() <= MOST_AT_ONCE ? "" : "This is only the start. Pass the name of a section as `section`.\n") };
	}
	std::string names;
	while (start < text.size()) {
		const std::size_t end = next_section(text, start + SECTION.size());
		const std::string_view heading = text.substr(start + SECTION.size(), text.find('\n', start) - start - SECTION.size());
		if (plain(heading) == plain(section)) {
			return { std::string(text.substr(start, end - start)) };
		}
		names += (names.empty() ? "" : ", ") + std::string(heading);
		start = end;
	}
	return refusal(remote::code::NOT_FOUND, "This guide has no such section. " + (names.empty() ? "It has none." : "Its sections: " + names + "."));
}

HelpPlace help_after(std::string_view code, std::string_view tool, std::string_view view) {
	const auto help = std::find_if(std::begin(HELP), std::end(HELP), [code](const Help &one) { return one.code == code; });
	if (help != std::end(HELP)) {
		return help->place;
	}
	if (tool == "guide") {
		return { "start", "Which guide?" };
	}
	if (tool == "input") {
		return { "input", "" };
	}
	if (code == remote::code::BAD_VALUE) {
		return { "reference", tool };
	}
	if (tool == "inspect") {
		return { view == "screenshot" ? "picture" : "inspect", "" };
	}
	return { tool == "session" ? "connect" : tool, "" };
}

ToolAnswer with_topic(ToolAnswer answer, std::string_view tool, std::string_view view) {
	if (answer.is_error) {
		const std::string_view code = std::string_view(answer.text).substr(0, answer.text.find(':'));
		const HelpPlace place = help_after(code, tool, view);
		answer.text += "\nMore help: `guide` with the topic " + std::string(place.topic) + (place.section.empty() ? "" : " and the section \"" + std::string(place.section) + "\"") + ".";
	}
	return answer;
}

} // namespace gubbins::pitwall
