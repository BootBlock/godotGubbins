// Pins the errors and warnings that a benchmark's run keeps. The regressions each catches: a message of every frame that
// fills the list, one past the limit that is not counted, and a script error past the limit that spoils no run.
#include <doctest/doctest.h>

#include <string>

#include "modules/benchmark/logic/message_list.h"

using gubbins::benchmark::MessageList;
using gubbins::logic::LogKind;

TEST_CASE("the same message is kept once, with its first frame and its count") {
	MessageList list;
	list.add(LogKind::WARNING, "low", "a.gd:1", 7);
	list.add(LogKind::WARNING, "low", "a.gd:1", 8);
	list.add(LogKind::WARNING, "low", "a.gd:2", 9);
	list.add(LogKind::ENGINE_ERROR, "low", "a.gd:1", 9);
	const MessageList::Found found = list.found();
	REQUIRE(found.kept.size() == 3);
	CHECK(found.kept[0].times == 2);
	CHECK(found.kept[0].frame == 7);
	CHECK_FALSE(found.work_failed);
}

TEST_CASE("a message past the limit is counted, and one that stopped work still tells") {
	MessageList list;
	for (std::size_t index = 0; index < MessageList::MOST_KEPT; ++index) {
		list.add(LogKind::WARNING, std::to_string(index), "", 0);
	}
	list.add(LogKind::SCRIPT_ERROR, "stopped", "", 1);
	CHECK(list.found().kept.size() == MessageList::MOST_KEPT);
	CHECK(list.found().not_kept == 1);
	CHECK(list.found().work_failed);
	list.clear();
	CHECK(list.found().kept.empty());
	CHECK_FALSE(list.found().work_failed);
}
