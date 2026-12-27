// Pins what a scope's calls noted (their objects, results and elements) from the thread's stack to the note figures, on
// fed times (no clock). The regressions each catches: a frame's table that finds a key of the frame before, loses one it
// holds, or takes more than its room; a sweep that loses a key still wanted, or never comes to one that is not; a result
// compared with another object's, another scope's or another call's, or only with the frame before's (so work in a
// physics step slower than the frames, or on a cadence, never reads unchanged); two physics steps of one frame told apart
// by nothing; the results of freed objects, of ordinals no longer reached or of names no longer read that are kept for
// ever; a result with no room that is not reported, or is noted all the same; a
// share taken over every call rather than the calls judged or noted, one that drifts as the window rolls, or one that
// reads 0 with nothing noted; a mean that counts calls that gave no elements; a scaling given under 32 calls or under
// twice the elements, of the wrong slope, or of the time of a scope nested in it; elements that land on another scope of the stack, or a result noted on a
// plain end; and notes kept for a name no note figure watches.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>

#include "modules/capture/logic/frame_table.h"
#include "modules/capture/logic/scaling_fit.h"
#include "modules/capture/logic/scope_notes.h"
#include "modules/capture/logic/scope_totals.h"
#include "modules/capture/logic/thread_scopes.h"

using gubbins::capture::Change;
using gubbins::capture::ChangeNotes;
using gubbins::capture::FrameKey;
using gubbins::capture::FrameStep;
using gubbins::capture::FrameTable;
using gubbins::capture::NoteCounts;
using gubbins::capture::NoteWindow;
using gubbins::capture::ScalingFit;
using gubbins::capture::ScopeSpan;
using gubbins::capture::ScopeTotals;
using gubbins::capture::ScopeWindows;
using gubbins::capture::Sight;
using gubbins::capture::SpanNotes;
using gubbins::capture::ThreadScopes;

namespace {

/// No object has been freed.
constexpr auto none_gone = [](std::uint64_t /*subject*/) { return false; };

/// The slope of `calls` calls whose elements cycle through `sizes` values from 10, each doubling the last, and whose
/// time is 0.01 ms times the elements to the power `power`.
double slope_of(std::size_t calls, std::size_t sizes, double power) {
	ScalingFit fit(1200);
	for (std::size_t call = 0; call < calls; ++call) {
		const std::uint32_t elements = 10U << static_cast<std::uint32_t>(call % sizes);
		fit.add(elements, 0.01 * std::pow(static_cast<double>(elements), power));
	}
	return fit.slope();
}

} // namespace

TEST_CASE("a frame table holds each key once until its clear, and no more than its room") {
	FrameTable<int> table(3);
	*table.insert(FrameKey{ 1, 7 }).value = 10;
	*table.insert(FrameKey{ 1, 8 }).value = 20; // the second part tells keys apart
	*table.insert(FrameKey{ 2, 7 }).value = 30;
	CHECK(table.size() == 3);
	CHECK(table.insert(FrameKey{ 3, 7 }).value == nullptr); // full
	const FrameTable<int>::Inserted again = table.insert(FrameKey{ 1, 8 }); // held already, so not refused
	REQUIRE(again.value != nullptr);
	CHECK_FALSE(again.added);
	CHECK(*again.value == 20);
	CHECK(table.find(FrameKey{ 9, 9 }) == nullptr);

	table.clear();
	CHECK(table.size() == 0);
	CHECK(table.find(FrameKey{ 1, 7 }) == nullptr);
	const FrameTable<int>::Inserted fresh = table.insert(FrameKey{ 1, 7 });
	REQUIRE(fresh.value != nullptr);
	CHECK(fresh.added);
	CHECK(*fresh.value == 0); // nothing of the frame before is left in the slot
}

TEST_CASE("a table swept while it is used keeps every key it is not told to drop") {
	// Against a plain map, over a table small enough that its runs of keys collide and wrap round its end.
	FrameTable<std::uint32_t> table(16);
	std::map<std::uint64_t, std::uint32_t> kept;
	std::uint32_t random = 1;
	bool agrees = true;
	for (std::uint32_t round = 0; round < 4000; ++round) {
		random = random * 1664525U + 1013904223U;
		const std::uint64_t first = (random >> 16U) % 40U;
		const FrameTable<std::uint32_t>::Inserted found = table.insert(FrameKey{ first, 0 });
		if (found.value != nullptr) {
			agrees = agrees && found.added == !kept.contains(first);
			*found.value = round;
			kept[first] = round;
		} else {
			agrees = agrees && kept.size() == 16 && !kept.contains(first);
		}
		// Drop the keys of one remainder, a few slots at a time, and at times all of them at once.
		const std::uint64_t dropped = (random >> 8U) % 5U;
		const auto gone = [&](const FrameKey &key, std::uint32_t value) {
			agrees = agrees && kept.contains(key.first) && kept[key.first] == value;
			if (key.first % 5U != dropped) {
				return false;
			}
			kept.erase(key.first);
			return true;
		};
		if (round % 7 == 0) {
			table.erase_if(gone);
			agrees = agrees && std::none_of(kept.begin(), kept.end(),
									   [&](const auto &entry) { return entry.first % 5U == dropped; });
		} else {
			table.sweep(3, gone);
		}
		agrees = agrees && table.size() == kept.size();
		for (std::uint64_t key = 0; key < 40; ++key) {
			const std::uint32_t *value = table.find(FrameKey{ key, 0 });
			agrees = agrees && (value != nullptr) == kept.contains(key) && (value == nullptr || *value == kept[key]);
		}
	}
	CHECK(agrees);
}

TEST_CASE("a result is compared with its own object's last, whatever order the calls come in") {
	ChangeNotes notes;
	CHECK(notes.note(1, 100, 0xAAAA) == Change::CHANGED); // nothing before it
	CHECK(notes.note(1, 200, 0xBBBB) == Change::CHANGED);
	notes.next_frame(none_gone);
	// The two objects' calls in the other order, each with the result it had: a key without the object would compare
	// each with the other's.
	CHECK(notes.note(1, 200, 0xBBBB) == Change::UNCHANGED);
	CHECK(notes.note(1, 100, 0xAAAA) == Change::UNCHANGED);
	notes.next_frame(none_gone);
	CHECK(notes.note(1, 100, 0xBBBB) == Change::CHANGED); // the other object's result is no match
	CHECK(notes.note(2, 200, 0xBBBB) == Change::CHANGED); // nor is another scope's
}

TEST_CASE("a call with no object is compared with the same call last time, by its ordinal") {
	ChangeNotes notes;
	notes.note(3, 0, 1);
	notes.note(4, 0, 9); // another scope's call moves no ordinal of this one
	notes.note(3, 0, 2);
	notes.next_frame(none_gone);
	CHECK(notes.note(3, 0, 1) == Change::UNCHANGED);
	CHECK(notes.note(3, 0, 3) == Change::CHANGED);
	CHECK(notes.note(3, 0, 2) == Change::CHANGED); // there was no third call
	notes.next_frame(none_gone);
	CHECK(notes.note(3, 1, 3) == Change::CHANGED); // the object of id 1 is not the second call
}

TEST_CASE("a result is compared with its call's last, however many frames ago it ran") {
	ChangeNotes notes;
	CHECK(notes.note(1, 5, 42) == Change::CHANGED);
	CHECK(notes.note(2, 0, 43) == Change::CHANGED);
	for (std::uint32_t frame = 0; frame < 3 * ChangeNotes::STALE_FRAMES; ++frame) {
		notes.next_frame(none_gone);
	}
	CHECK(notes.note(1, 5, 42) == Change::UNCHANGED);
	CHECK(notes.note(2, 0, 43) == Change::UNCHANGED);
	notes.next_frame(none_gone);
	notes.next_frame(none_gone);
	CHECK(notes.note(1, 5, 7) == Change::CHANGED);
	notes.next_frame(none_gone);
	CHECK(notes.note(1, 5, 42) == Change::CHANGED); // the last, never one before it
	notes.clear();
	CHECK(notes.note(1, 5, 42) == Change::CHANGED);
}

TEST_CASE("each physics step of a frame is compared with the step before it, and apart from the process step") {
	ThreadScopes scopes(ThreadScopes::OpenBefore::NOTHING, 64);
	scopes.restart(1);
	ChangeNotes notes;
	std::vector<Change> changes;
	const auto call = [&](std::uint32_t result, const FrameStep &step) {
		scopes.begin(1, 0);
		scopes.end_with(1, result, step);
	};
	const auto close_frame = [&] {
		changes.clear();
		scopes.drain([&](const ScopeSpan &span) {
			if (span.starts_step()) {
				notes.next_step();
			}
			changes.push_back(notes.note(span.id, span.subject, span.result_hash, span.in_physics()));
		});
		notes.next_frame(none_gone);
	};
	const std::vector<Change> both_changed{ Change::CHANGED, Change::CHANGED };
	const std::vector<Change> both_unchanged{ Change::UNCHANGED, Change::UNCHANGED };

	call(10, FrameStep{ 1, true });
	call(20, FrameStep{ 1, true });
	close_frame();
	CHECK(changes == both_changed);
	// A slow frame runs three steps: their calls are the first and the second of each, never the third to the sixth.
	for (std::uint64_t step = 2; step <= 4; ++step) {
		call(10, FrameStep{ step, true });
		call(20, FrameStep{ step, true });
	}
	close_frame();
	CHECK(changes ==
			std::vector<Change>{ Change::UNCHANGED, Change::UNCHANGED, Change::UNCHANGED, Change::UNCHANGED,
					Change::UNCHANGED, Change::UNCHANGED });
	// The same name in the process step: other calls, whose results never stand in for the physics step's.
	call(30, FrameStep{ 4, false });
	call(40, FrameStep{ 4, false });
	close_frame();
	CHECK(changes == both_changed);
	call(10, FrameStep{ 5, true });
	call(20, FrameStep{ 5, true });
	close_frame();
	CHECK(changes == both_unchanged);
}

TEST_CASE("a step whose first result was dropped is still told apart by its next") {
	ThreadScopes scopes(ThreadScopes::OpenBefore::NOTHING, 2);
	scopes.restart(1);
	for (std::uint64_t step = 1; step <= 3; ++step) {
		scopes.begin(1, 0);
		scopes.end_with(1, 7, FrameStep{ step, true }); // the third finds the ring full
	}
	CHECK(scopes.dropped() == 1);
	scopes.drain([](const ScopeSpan & /*span*/) {});
	scopes.begin(1, 0);
	scopes.end_with(1, 7, FrameStep{ 3, true });
	std::vector<ScopeSpan> spans;
	scopes.drain([&](const ScopeSpan &span) { spans.push_back(span); });
	REQUIRE(spans.size() == 1);
	CHECK(spans[0].starts_step());
}

TEST_CASE("a result with no room is not noted and is reported, and those kept go on being compared") {
	ChangeNotes notes;
	for (std::size_t subject = 1; subject <= ChangeNotes::MAX_KEYS; ++subject) {
		notes.note(1, subject, 7);
	}
	CHECK_FALSE(notes.overflowed());
	CHECK(notes.note(1, ChangeNotes::MAX_KEYS + 1, 7) == Change::NOT_NOTED);
	CHECK(notes.overflowed());
	notes.next_frame(none_gone);
	CHECK(notes.note(1, 1, 7) == Change::UNCHANGED);
	CHECK(notes.note(1, ChangeNotes::MAX_KEYS, 7) == Change::UNCHANGED);
	CHECK(notes.overflowed()); // the fault stands
}

TEST_CASE("objects made and freed for ever never fill the table") {
	ChangeNotes notes;
	constexpr std::uint64_t A_FRAME = 1000;
	for (std::uint64_t frame = 0; frame < 200; ++frame) {
		for (std::uint64_t index = 1; index <= A_FRAME; ++index) {
			notes.note(1, frame * A_FRAME + index, 7);
		}
		const std::uint64_t freed_to = frame * A_FRAME; // each is freed in the frame after its own
		notes.next_frame([freed_to](std::uint64_t subject) { return subject <= freed_to; });
	}
	CHECK_FALSE(notes.overflowed());
	CHECK(notes.size() < ChangeNotes::MAX_KEYS);
}

TEST_CASE("calls no longer made give their room up once the table is more than half full, and no sooner") {
	constexpr std::uint32_t FEW = 100;
	const auto run = [](std::size_t burst) {
		ChangeNotes notes;
		for (std::size_t call = 0; call < burst; ++call) {
			notes.note(1, 0, 7);
		}
		for (std::uint32_t frame = 0; frame < 2 * ChangeNotes::STALE_FRAMES; ++frame) {
			notes.next_frame(none_gone);
			for (std::uint32_t call = 0; call < FEW; ++call) {
				notes.note(2, 0, 7);
			}
		}
		return notes.size();
	};
	CHECK(run(ChangeNotes::MAX_KEYS / 4) == ChangeNotes::MAX_KEYS / 4 + FEW);
	CHECK(run(ChangeNotes::MAX_KEYS - FEW) <= ChangeNotes::MAX_KEYS / 2 + FEW);
}

TEST_CASE("a name forgotten leaves the results of the others") {
	ChangeNotes notes;
	for (std::uint64_t subject = 1; subject <= 500; ++subject) {
		notes.note(1, subject, 7);
		notes.note(2, subject, 7);
		notes.note(1, 0, 7);
	}
	notes.forget(1);
	CHECK(notes.size() == 500);
	CHECK(notes.note(1, 1, 7) == Change::CHANGED);
	CHECK(notes.note(2, 1, 7) == Change::UNCHANGED);
}

TEST_CASE("the shares are of the calls judged and noted, over the window's frames alone") {
	NoteWindow window(2);
	CHECK(std::isnan(window.unseen_percent()));
	CHECK(std::isnan(window.unchanged_percent()));
	CHECK(std::isnan(window.mean_elements()));

	ScopeSpan plain;
	ScopeSpan counted;
	counted.notes = gubbins::capture::span_notes::HAS_ELEMENTS;
	counted.elements = 30;
	NoteCounts first;
	first.add(plain, SpanNotes{ Sight::UNSEEN, Change::UNCHANGED });
	first.add(plain, SpanNotes{ Sight::SEEN, Change::CHANGED });
	first.add(plain, SpanNotes{ Sight::UNSEEN, Change::UNCHANGED });
	first.add(plain, SpanNotes{ Sight::UNSEEN, Change::NOT_NOTED });
	first.add(counted, SpanNotes{}); // neither judged nor noted: it dilutes neither share
	window.push(first);
	CHECK(window.unseen_percent() == doctest::Approx(75.0));
	CHECK(window.unchanged_percent() == doctest::Approx(200.0 / 3.0));
	CHECK(window.mean_elements() == doctest::Approx(30.0)); // of the one call that gave them

	NoteCounts second;
	second.add(plain, SpanNotes{ Sight::SEEN, Change::CHANGED });
	window.push(second);
	window.push(second); // the first frame leaves the window
	CHECK(window.count() == 2);
	CHECK(window.unseen_percent() == 0.0);
	CHECK(window.unchanged_percent() == 0.0);
	CHECK(std::isnan(window.mean_elements()));
	CHECK(window.sum().judged == 2);
	window.clear();
	CHECK(std::isnan(window.unseen_percent()));
}

TEST_CASE("the scaling is the power the time grows by") {
	CHECK(slope_of(64, 4, 1.0) == doctest::Approx(1.0).epsilon(0.001));
	CHECK(slope_of(64, 4, 2.0) == doctest::Approx(2.0).epsilon(0.001));
	CHECK(std::abs(slope_of(64, 4, 0.0)) < 0.001);
}

TEST_CASE("the scaling is unknown under 32 calls, or where the elements span less than twice") {
	CHECK(std::isnan(slope_of(31, 4, 1.0)));
	CHECK(slope_of(32, 4, 1.0) == doctest::Approx(1.0).epsilon(0.001));
	CHECK(slope_of(32, 2, 1.0) == doctest::Approx(1.0).epsilon(0.001)); // 10 and 20: just twice
	CHECK(std::isnan(slope_of(64, 1, 1.0))); // one size

	ScalingFit narrow(1200);
	for (std::uint32_t call = 0; call < 64; ++call) {
		narrow.add(call % 2 == 0 ? 10U : 19U, call % 2 == 0 ? 1.0 : 2.0);
	}
	CHECK(std::isnan(narrow.slope()));

	ScalingFit passed_over(1200);
	for (std::uint32_t call = 0; call < 64; ++call) {
		passed_over.add(0, 1.0); // no element: no logarithm
		passed_over.add(10, 0.0); // shorter than the clock tells
	}
	CHECK(passed_over.count() == 0);
	CHECK(std::isnan(passed_over.slope()));
}

TEST_CASE("the scaling follows the last calls and forgets those past its ring") {
	ScalingFit fit(32);
	for (std::uint32_t call = 0; call < 32; ++call) {
		const std::uint32_t elements = 10U << (call % 3U);
		fit.add(elements, static_cast<double>(elements) * elements);
	}
	CHECK(fit.slope() == doctest::Approx(2.0).epsilon(0.001));
	for (std::uint32_t call = 0; call < 32; ++call) {
		const std::uint32_t elements = 10U << (call % 3U);
		fit.add(elements, static_cast<double>(elements));
	}
	CHECK(fit.count() == 32);
	CHECK(fit.slope() == doctest::Approx(1.0).epsilon(0.001)); // worked out afresh after the adds
}

TEST_CASE("a span carries its own scope's object, elements and result") {
	ThreadScopes scopes(ThreadScopes::OpenBefore::NOTHING, 16);
	scopes.restart(1);
	scopes.set_elements(5); // nothing open: no one's
	scopes.begin(1, 0, 77);
	scopes.set_elements(3);
	scopes.set_elements(4); // the last count stands
	scopes.begin(2, 10);
	scopes.end_with(20, 0xC0FFEE);
	scopes.end(30);
	std::vector<ScopeSpan> spans;
	scopes.drain([&](const ScopeSpan &span) { spans.push_back(span); });
	REQUIRE(spans.size() == 2);
	CHECK(spans[0].subject == 0);
	CHECK_FALSE(spans[0].has_elements()); // the outer scope's count is not the inner's
	CHECK(spans[0].has_result());
	CHECK(spans[0].result_hash == 0xC0FFEE);
	CHECK(spans[1].subject == 77);
	CHECK(spans[1].has_elements());
	CHECK(spans[1].elements == 4);
	CHECK_FALSE(spans[1].has_result());
}

TEST_CASE("a count given past the stack's depth goes to no scope") {
	ThreadScopes scopes(ThreadScopes::OpenBefore::NOTHING, 256);
	scopes.restart(1);
	for (std::size_t level = 0; level <= ThreadScopes::MAX_DEPTH; ++level) {
		scopes.begin(1, 0);
	}
	scopes.set_elements(9); // the innermost is the one not recorded
	for (std::size_t level = 0; level <= ThreadScopes::MAX_DEPTH; ++level) {
		scopes.end(1);
	}
	bool any = false;
	scopes.drain([&](const ScopeSpan &span) { any = any || span.has_elements(); });
	CHECK_FALSE(any);
}

TEST_CASE("the scaling is of a scope's own time, not of a scope's nested in it") {
	gubbins::capture::ThreadScopes scopes(gubbins::capture::ThreadScopes::OpenBefore::NOTHING, 256);
	scopes.restart(1);
	gubbins::capture::OwnTimes own;
	ScopeWindows windows(4);
	windows.watch(1, true);
	// Its own time is in line with its elements. The scope inside it takes the square of them.
	std::int64_t now = 0;
	for (std::uint32_t call = 0; call < 40; ++call) {
		const std::uint32_t elements = 10U << (call % 3U);
		scopes.begin(1, now);
		scopes.set_elements(elements);
		scopes.begin(2, now);
		now += static_cast<std::int64_t>(elements) * elements;
		scopes.end(now);
		now += static_cast<std::int64_t>(elements) * 10;
		scopes.end(now);
	}
	scopes.drain([&](const ScopeSpan &span) { windows.add_call(span, own.of(span)); });
	CHECK(windows.scaling(1) == doctest::Approx(1.0).epsilon(0.001));
}

TEST_CASE("the note figures read a name only while its notes are watched") {
	ScopeWindows windows(4);
	windows.watch(1, true);
	windows.watch(2); // its time alone
	CHECK(windows.notes_watched(1));
	CHECK_FALSE(windows.notes_watched(2));

	ScopeTotals frame;
	for (std::uint32_t call = 0; call < 32; ++call) {
		ScopeSpan span;
		span.id = 1;
		span.notes = gubbins::capture::span_notes::HAS_ELEMENTS;
		span.elements = 10U << (call % 3U);
		span.end_usec = static_cast<std::int64_t>(span.elements) * 100;
		frame.add(span, SpanNotes{ call % 4 == 0 ? Sight::SEEN : Sight::UNSEEN, Change::UNCHANGED });
		windows.add_call(span, span.end_usec);
		span.id = 2;
		frame.add(span);
		windows.add_call(span, span.end_usec);
	}
	windows.push(frame);
	CHECK(windows.unseen_percent(1) == doctest::Approx(75.0));
	CHECK(windows.unchanged_percent(1) == doctest::Approx(100.0));
	CHECK(windows.mean_elements(1) > 10.0);
	CHECK(windows.scaling(1) == doctest::Approx(1.0).epsilon(0.001));
	CHECK(std::isnan(windows.unseen_percent(2)));
	CHECK(std::isnan(windows.scaling(2)));
	CHECK(windows.mean_calls(2) == doctest::Approx(32.0));

	frame.clear();
	CHECK(frame.notes(1) == NoteCounts{});
	windows.clear();
	CHECK(std::isnan(windows.unseen_percent(1)));
	CHECK(std::isnan(windows.scaling(1)));
	CHECK(windows.notes_watched(1)); // a clear keeps what is watched
}
