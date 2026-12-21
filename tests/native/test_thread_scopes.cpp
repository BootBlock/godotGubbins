// Pins ThreadScopes and its SpanRing, one thread's cost scopes. The regressions each catches: a span closed with the
// wrong scope's start or name (nesting unwound out of order), a depth off by one, an end with no scope open that
// crashes or closes something or goes uncounted on the main thread, the end of a scope begun before the recording on
// another thread counted as a fault (even after scopes of the recording begun and ended inside it), a scope past the
// stack's depth that corrupts the stack or unbalances its end, a full ring that overwrites unread spans rather than
// counting the drop, a scope nested in one of its own name not marked, and spans lost or duplicated between a
// producing thread and the draining one.
#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <thread>
#include <vector>

#include "modules/capture/logic/span_ring.h"
#include "modules/capture/logic/thread_scopes.h"

using gubbins::capture::ScopeSpan;
using gubbins::capture::SpanRing;
using gubbins::capture::ThreadScopes;
using OpenBefore = gubbins::capture::ThreadScopes::OpenBefore;

namespace {

std::vector<ScopeSpan> drained(ThreadScopes &scopes) {
	std::vector<ScopeSpan> spans;
	scopes.drain([&](const ScopeSpan &span) { spans.push_back(span); });
	return spans;
}

} // namespace

TEST_CASE("nested scopes close innermost first, each with its own start, name and depth") {
	ThreadScopes scopes(OpenBefore::NOTHING, 16);
	scopes.restart(1);
	scopes.begin(10, 1'000);
	scopes.begin(11, 1'200);
	CHECK(scopes.depth() == 2);
	CHECK(scopes.open_at(0) == 10);
	CHECK(scopes.open_at(1) == 11);
	scopes.end(1'500);
	scopes.end(2'000);
	CHECK(scopes.depth() == 0);
	const std::vector<ScopeSpan> spans = drained(scopes);
	REQUIRE(spans.size() == 2);
	CHECK(spans[0].id == 11);
	CHECK(spans[0].start_usec == 1'200);
	CHECK(spans[0].end_usec == 1'500);
	CHECK(spans[0].depth == 1);
	CHECK(spans[0].generation == 1);
	CHECK(spans[1].id == 10);
	CHECK(spans[1].start_usec == 1'000);
	CHECK(spans[1].end_usec == 2'000);
	CHECK(spans[1].depth == 0);
	CHECK(spans[1].ms() == doctest::Approx(1.0));
	CHECK(drained(scopes).empty()); // a drain takes each span once
}

TEST_CASE("an end with no scope open is counted and closes nothing") {
	ThreadScopes scopes(OpenBefore::NOTHING, 16);
	scopes.restart(1);
	scopes.begin(3, 0);
	scopes.end(10);
	scopes.end(20); // nothing open
	CHECK(scopes.unmatched_ends() == 1);
	CHECK(drained(scopes).size() == 1);
	scopes.begin(4, 30);
	scopes.end(40);
	const std::vector<ScopeSpan> spans = drained(scopes);
	REQUIRE(spans.size() == 1);
	CHECK(spans[0].id == 4); // the stack is whole after the fault
	CHECK(spans[0].depth == 0);
}

TEST_CASE("on the main thread, which has nothing open as a recording starts, every end with nothing open is a fault") {
	ThreadScopes scopes(OpenBefore::NOTHING, 16);
	scopes.restart(1);
	scopes.end(5); // before any begin
	CHECK(scopes.unmatched_ends() == 1);
	scopes.begin(1, 10);
	scopes.end(11);
	scopes.end(12);
	CHECK(scopes.unmatched_ends() == 2);
	scopes.begin(2, 20);
	scopes.restart(2); // a new recording forgets what was open
	CHECK(scopes.depth() == 0);
	CHECK(scopes.generation() == 2);
	scopes.end(25);
	CHECK(scopes.unmatched_ends() == 3);
}

TEST_CASE("on another thread, a scope begun before the recording ends in silence around the recording's own scopes") {
	ThreadScopes scopes(OpenBefore::UNKNOWN, 16);
	scopes.restart(1);
	// An outer scope begun before the recording, then one of the recording's inside it, then the outer's end.
	scopes.begin(1, 10);
	scopes.end(11);
	scopes.end(12);
	CHECK(scopes.unmatched_ends() == 0);
	REQUIRE(drained(scopes).size() == 1);
	// Two outer scopes, the second ended after another scope of the recording: still no fault.
	scopes.end(13);
	scopes.begin(2, 20);
	scopes.end(21);
	scopes.end(22);
	CHECK(scopes.unmatched_ends() == 0);
	// A restart (a new recording) changes nothing: what was open before it is not known either.
	scopes.begin(3, 30);
	scopes.restart(2);
	scopes.end(35);
	CHECK(scopes.unmatched_ends() == 0);
	CHECK(scopes.depth() == 0);
}

TEST_CASE("scopes past the stack's depth are counted, passed over with their ends, and the stack stays balanced") {
	ThreadScopes scopes(OpenBefore::NOTHING, 256);
	scopes.restart(1);
	for (std::size_t level = 0; level < ThreadScopes::MAX_DEPTH + 2; ++level) {
		scopes.begin(static_cast<gubbins::capture::ScopeId>(level), static_cast<std::int64_t>(level));
	}
	CHECK(scopes.depth() == ThreadScopes::MAX_DEPTH);
	CHECK(scopes.too_deep() == 2);
	for (std::size_t level = 0; level < ThreadScopes::MAX_DEPTH + 2; ++level) {
		scopes.end(1'000);
	}
	CHECK(scopes.depth() == 0);
	CHECK(scopes.unmatched_ends() == 0);
	const std::vector<ScopeSpan> spans = drained(scopes);
	REQUIRE(spans.size() == ThreadScopes::MAX_DEPTH);
	CHECK(spans.front().id == ThreadScopes::MAX_DEPTH - 1); // the deepest kept closed first
	CHECK(spans.back().id == 0);
}

TEST_CASE("a full ring counts the spans it drops and keeps those it holds") {
	ThreadScopes scopes(OpenBefore::NOTHING, 4);
	scopes.restart(1);
	for (std::int64_t index = 0; index < 6; ++index) {
		scopes.begin(static_cast<gubbins::capture::ScopeId>(index), index * 10);
		scopes.end(index * 10 + 5);
	}
	CHECK(scopes.dropped() == 2);
	const std::vector<ScopeSpan> spans = drained(scopes);
	REQUIRE(spans.size() == 4);
	CHECK(spans[0].id == 0);
	CHECK(spans[3].id == 3);
	scopes.begin(9, 100);
	scopes.end(110);
	CHECK(drained(scopes).size() == 1); // room again once drained
}

TEST_CASE("a scope nested in one of its own name is marked") {
	ThreadScopes scopes(OpenBefore::NOTHING, 16);
	scopes.restart(1);
	scopes.begin(7, 0);
	scopes.begin(8, 1);
	scopes.begin(7, 2);
	scopes.end(3);
	scopes.end(4);
	scopes.end(5);
	const std::vector<ScopeSpan> spans = drained(scopes);
	REQUIRE(spans.size() == 3);
	CHECK(spans[0].id == 7);
	CHECK(spans[0].nested_in_self());
	CHECK_FALSE(spans[1].nested_in_self());
	CHECK_FALSE(spans[2].nested_in_self());
}

TEST_CASE("a ring's spans cross from their thread to the draining one, each once and in order") {
	SpanRing ring(1024);
	constexpr std::int64_t SPANS = 200'000;
	std::thread producer([&] {
		for (std::int64_t index = 0; index < SPANS;) {
			ScopeSpan span;
			span.start_usec = index;
			if (ring.push(span)) {
				++index;
			}
		}
	});
	std::int64_t next = 0;
	bool in_order = true;
	while (next < SPANS) {
		ring.drain([&](const ScopeSpan &span) {
			in_order = in_order && span.start_usec == next;
			++next;
		});
	}
	producer.join();
	CHECK(in_order);
	CHECK(next == SPANS);
}
