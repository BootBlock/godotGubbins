#include "pitwall/guides.h"

#include <algorithm>
#include <utility>

#include "modules/remote/logic/message.h"

namespace gubbins::pitwall {

namespace {

constexpr std::string_view HEADER_LINE = "---\n";

struct Help {
	std::string_view code;
	std::string_view topic;
};
/// The codes whose cure does not depend on the tool.
constexpr Help HELP[] = {
	{ code::NO_GAME, "connect" },
	{ code::SEVERAL_GAMES, "connect" },
	{ code::START_FAILED, "connect" },
	{ code::GAME_ENDED, "logs" },
	{ code::CURSOR_EXPIRED, "start" },
	{ remote::code::TOO_LONG, "start" },
	{ remote::code::NO_PICTURE, "picture" },
	{ remote::code::NOT_ALLOWED, "privacy" },
	{ remote::code::NOT_ANSWERING, "logs" },
	{ remote::code::VERSION_DIFFERS, "reference" },
	{ remote::code::BUSY, "reference" },
};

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

std::string_view topic_after(std::string_view code, std::string_view tool, std::string_view view) {
	const auto help = std::find_if(std::begin(HELP), std::end(HELP), [code](const Help &one) { return one.code == code; });
	if (help != std::end(HELP)) {
		return help->topic;
	}
	if (tool == "inspect") {
		return view == "screenshot" ? "picture" : "inspect";
	}
	return tool == "logs" || tool == "watch" || tool == "input" ? tool : tool == "session" ? "connect" : "start";
}

ToolAnswer with_topic(ToolAnswer answer, std::string_view tool, std::string_view view) {
	if (answer.is_error) {
		const std::string_view code = std::string_view(answer.text).substr(0, answer.text.find(':'));
		answer.text += "\nMore help: `guide` with the topic " + std::string(topic_after(code, tool, view)) + ".";
	}
	return answer;
}

} // namespace gubbins::pitwall
