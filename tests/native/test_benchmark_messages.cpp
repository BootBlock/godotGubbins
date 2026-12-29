// Pins the errors and warnings that a benchmark's run keeps. The regressions each catches: a message of every frame that
// fills the list, one past the limit that is not counted, a script error that many warnings hide, and a message of the
// warm-up that comes again in a measured frame and has no number.
#include <doctest/doctest.h>

#include <string>

#include "modules/benchmark/logic/message_list.h"

using gubbins::benchmark::MessageList;
using gubbins::benchmark::RunMessage;
using gubbins::logic::LogKind;

namespace {

RunMessage message(LogKind kind, const std::string &text, std::int64_t line = 1) {
	RunMessage made;
	made.kind = kind;
	made.text = text;
	made.file = "a.gd";
	made.line = line;
	return made;
}

} // namespace

TEST_CASE("the same message is kept once, with its first measured frame and its count") {
	MessageList list;
	list.add(message(LogKind::WARNING, "low"));
	CHECK(list.found().kept[0].frame == 0);
	list.open_frame(4);
	list.add(message(LogKind::WARNING, "low"));
	list.open_frame(5);
	list.add(message(LogKind::WARNING, "low"));
	list.add(message(LogKind::WARNING, "low", 2));
	list.add(message(LogKind::ENGINE_ERROR, "low"));
	const MessageList::Found found = list.found();
	REQUIRE(found.kept.size() == 3);
	CHECK(found.kept[0].times == 3);
	CHECK(found.kept[0].frame == 4);
	CHECK(found.kept[1].frame == 5);
	CHECK_FALSE(found.work_failed);
}

TEST_CASE("a frame that was not measured gives its messages no number") {
	MessageList list;
	list.open_frame(3);
	list.add(message(LogKind::WARNING, "before"));
	list.open_frame(4);
	list.add(message(LogKind::WARNING, "away"));
	list.leave_frame_out();
	CHECK(list.found().kept[0].frame == 3);
	CHECK(list.found().kept[1].frame == 0);
	list.add(message(LogKind::WARNING, "away"));
	CHECK(list.found().kept[1].frame == 4);
}

TEST_CASE("a message past the limit is counted, and warnings hide no error that stopped work") {
	MessageList list;
	for (std::size_t index = 0; index <= MessageList::MOST_KEPT; ++index) {
		list.add(message(LogKind::WARNING, std::to_string(index)));
	}
	list.add(message(LogKind::SCRIPT_ERROR, "stopped"));
	const MessageList::Found found = list.found();
	REQUIRE(found.kept.size() == MessageList::MOST_KEPT + 1);
	CHECK(found.kept.back().text == "stopped");
	CHECK(found.not_kept == 1);
	CHECK(found.work_failed);
}
