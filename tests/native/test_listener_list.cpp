// Pins ListenerList, the listeners a sampler or the cost scopes' recording tells. The regressions each catches: a
// listener listed twice (told twice a frame); a listener removed while they are told still told, or one after it
// skipped; one added while they are told not told until the next telling; a removal inside a nested telling swept
// while the outer telling still walks the list (a listener skipped); and a removed place never swept.
#include <doctest/doctest.h>

#include <vector>

#include "core/logic/listener_list.h"

using gubbins::logic::ListenerList;

namespace {

struct Listener {
	int id = 0;
	std::vector<int> *told = nullptr;
};

} // namespace

TEST_CASE("each listener is listed once and told in the order added") {
	std::vector<int> told;
	Listener first{ 1, &told };
	Listener second{ 2, &told };
	ListenerList<Listener> list(4);
	list.add(&first);
	list.add(&second);
	list.add(&first);
	list.add(nullptr);
	CHECK(list.size() == 2);
	list.tell([](Listener &listener) { listener.told->push_back(listener.id); });
	CHECK(told == std::vector<int>{ 1, 2 });
	list.remove(&first);
	CHECK(list.size() == 1);
}

TEST_CASE("a listener removed or added while they are told is told no more, or from then on") {
	std::vector<int> told;
	Listener first{ 1, &told };
	Listener second{ 2, &told };
	Listener third{ 3, &told };
	Listener added{ 4, &told };
	ListenerList<Listener> list;
	list.add(&first);
	list.add(&second);
	list.add(&third);
	list.tell([&](Listener &listener) {
		listener.told->push_back(listener.id);
		if (listener.id == 1) {
			list.remove(&second); // never told
			list.remove(&first); // itself: its place left empty, so the third is not skipped
			list.add(&added);
		}
	});
	CHECK(told == std::vector<int>{ 1, 3, 4 });
	CHECK(list.size() == 2); // the empty places swept as the telling ended
}

TEST_CASE("a removal inside a nested telling waits for the outermost to end") {
	std::vector<int> told;
	Listener first{ 1, &told };
	Listener second{ 2, &told };
	Listener third{ 3, &told };
	ListenerList<Listener> list;
	list.add(&first);
	list.add(&second);
	list.add(&third);
	bool nested = false;
	list.tell([&](Listener &listener) {
		listener.told->push_back(listener.id);
		if (listener.id == 1 && !nested) {
			nested = true;
			list.tell([&](Listener &inner) {
				if (inner.id == 1) {
					list.remove(&first);
				}
			});
		}
	});
	// Swept inside the nested telling, the outer one would skip the second listener.
	CHECK(told == std::vector<int>{ 1, 2, 3 });
	CHECK(list.size() == 2);
}
