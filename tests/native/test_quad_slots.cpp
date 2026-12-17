// Pins QuadSlots, the instance buffer of a glyph batch. The regressions each catches: two writers handed overlapping
// slots (one's text drawn over the other's); growth that loses the quads written before it; an empty quad that still
// draws (a non-zero transform); a write that does not mark the buffer for sending, or a flush that leaves it marked
// (an unchanged frame that sends the buffer again); a rewrite of the same quads that marks it all the same; a released
// span not given back, so the buffer grows without end over rebuilds; and bounds that miss a quad (culled while shown).
#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/logic/quad_slots.h"

using gubbins::logic::encode_quad;
using gubbins::logic::Quad;
using gubbins::logic::QUAD_FLOATS;
using gubbins::logic::SlotSpan;

namespace {

/// The storage the engine's packed array stands for: a resizable run of floats, read through `ptr` and written
/// through `ptrw`.
struct Floats {
	std::vector<float> values;
	void resize(std::int64_t size) { values.resize(static_cast<std::size_t>(size)); }
	const float *ptr() const { return values.data(); }
	float *ptrw() { return values.data(); }
};

using Slots = gubbins::logic::QuadSlots<Floats>;

Quad quad_at(float x, float y) {
	Quad quad;
	quad.x = x;
	quad.y = y;
	quad.width = 7.0f;
	quad.height = 11.0f;
	quad.colour = { 0.25f, 0.5f, 0.75f, 1.0f };
	quad.source_x = 3.0f;
	quad.source_y = 5.0f;
	quad.source_width = 7.0f;
	quad.source_height = 11.0f;
	return quad;
}

/// The floats of slot `slot`.
std::array<float, QUAD_FLOATS> slot_of(const Slots &slots, std::uint32_t slot) {
	std::array<float, QUAD_FLOATS> floats{};
	const std::vector<float> &values = slots.floats().values;
	for (std::size_t index = 0; index < QUAD_FLOATS; ++index) {
		floats[index] = values[slot * QUAD_FLOATS + index];
	}
	return floats;
}

std::array<float, QUAD_FLOATS> encoded(const Quad &quad) {
	std::array<float, QUAD_FLOATS> floats{};
	encode_quad(quad, floats.data());
	return floats;
}

bool overlap(const SlotSpan &one, const SlotSpan &other) {
	return one.first < other.first + other.count && other.first < one.first + one.count;
}

} // namespace

TEST_CASE("a quad is a scaled, placed unit quad with its colour and source rect") {
	const std::array<float, QUAD_FLOATS> floats = encoded(quad_at(20.0f, 30.0f));
	// x.x, y.x, padding, origin.x, x.y, y.y, padding, origin.y
	CHECK(floats[0] == 7.0f);
	CHECK(floats[1] == 0.0f);
	CHECK(floats[3] == 20.0f);
	CHECK(floats[4] == 0.0f);
	CHECK(floats[5] == 11.0f);
	CHECK(floats[7] == 30.0f);
	CHECK(floats[8] == 0.25f);
	CHECK(floats[11] == 1.0f);
	CHECK(floats[12] == 3.0f);
	CHECK(floats[15] == 11.0f);
}

TEST_CASE("an empty quad has a zero-area transform") {
	Slots slots;
	const SlotSpan span = slots.reserve(2);
	slots.write(span, 0, quad_at(1.0f, 2.0f));
	slots.clear(span);
	const std::array<float, QUAD_FLOATS> floats = slot_of(slots, span.first);
	// The determinant of the basis: zero means the unit quad collapses to nothing.
	CHECK(floats[0] * floats[5] - floats[1] * floats[4] == 0.0f);
	CHECK(slot_of(slots, span.first + 1)[0] == 0.0f);
	CHECK(slot_of(slots, span.first + 1)[5] == 0.0f);
}

TEST_CASE("spans never overlap, across releases and reuse") {
	Slots slots;
	std::vector<SlotSpan> held;
	for (std::uint32_t count : { 40u, 12u, 40u, 3u, 40u, 9u }) {
		held.push_back(slots.reserve(count));
	}
	slots.release(held[1]);
	slots.release(held[3]);
	held[1] = slots.reserve(10); // fits the first hole
	held[3] = slots.reserve(5); // fits neither hole's rest: taken from the end
	for (std::size_t one = 0; one < held.size(); ++one) {
		CHECK(held[one].count > 0);
		for (std::size_t other = one + 1; other < held.size(); ++other) {
			CHECK_FALSE(overlap(held[one], held[other]));
		}
	}
	CHECK(held[1].first == 40); // first fit: the hole the 12 left
	CHECK(held[3].first == 144);
}

TEST_CASE("a reservation that grows the buffer keeps the quads written before it") {
	Slots slots;
	const SlotSpan first = slots.reserve(Slots::MIN_SLOTS);
	slots.write(first, 0, quad_at(1.0f, 2.0f));
	slots.write(first, Slots::MIN_SLOTS - 1, quad_at(3.0f, 4.0f));
	const std::uint32_t before = slots.slots();
	slots.flushed();
	const SlotSpan second = slots.reserve(5);
	CHECK(slots.slots() > before);
	CHECK(slots.grew());
	CHECK(slot_of(slots, first.first) == encoded(quad_at(1.0f, 2.0f)));
	CHECK(slot_of(slots, first.first + Slots::MIN_SLOTS - 1) == encoded(quad_at(3.0f, 4.0f)));
	// The grown slots hold empty quads.
	CHECK(slot_of(slots, second.first) == std::array<float, QUAD_FLOATS>{});
	CHECK(slot_of(slots, slots.slots() - 1) == std::array<float, QUAD_FLOATS>{});
}

TEST_CASE("a write marks the buffer dirty and a flush clears it") {
	Slots slots;
	const SlotSpan span = slots.reserve(4);
	slots.flushed();
	CHECK_FALSE(slots.dirty());
	slots.write(span, 2, quad_at(5.0f, 6.0f));
	CHECK(slots.dirty());
	slots.flushed();
	CHECK_FALSE(slots.dirty());
	CHECK_FALSE(slots.grew());
	CHECK_FALSE(slots.bounds_grew());
}

TEST_CASE("writing the quads a span holds already does not mark the buffer") {
	Slots slots;
	const SlotSpan span = slots.reserve(3);
	slots.write(span, 0, quad_at(5.0f, 6.0f));
	slots.write(span, 1, quad_at(12.0f, 6.0f));
	slots.clear(span, 2);
	slots.flushed();
	slots.write(span, 0, quad_at(5.0f, 6.0f));
	slots.write(span, 1, quad_at(12.0f, 6.0f));
	slots.clear(span, 2);
	CHECK_FALSE(slots.dirty());
	slots.write(span, 1, quad_at(13.0f, 6.0f));
	CHECK(slots.dirty());
}

TEST_CASE("released spans are reused, so rebuilds do not grow the buffer") {
	Slots slots;
	for (int build = 0; build < 20; ++build) {
		std::vector<SlotSpan> spans;
		for (int cell = 0; cell < 30; ++cell) {
			spans.push_back(slots.reserve(cell % 2 == 0 ? 40u : 9u));
		}
		for (const SlotSpan &span : spans) {
			slots.release(span);
		}
	}
	CHECK(slots.slots() <= 2u * (15u * 40u + 15u * 9u));
	// Every slot was given back, so the next reservation starts at the front.
	CHECK(slots.empty());
	CHECK(slots.reserve(1).first == 0);
	CHECK_FALSE(slots.empty());
}

TEST_CASE("a released span is emptied") {
	Slots slots;
	const SlotSpan span = slots.reserve(2);
	slots.write(span, 1, quad_at(5.0f, 6.0f));
	slots.flushed();
	slots.release(span);
	CHECK(slots.dirty());
	CHECK(slot_of(slots, span.first + 1) == std::array<float, QUAD_FLOATS>{});
}

TEST_CASE("the bounds cover every quad written, and an empty quad leaves them") {
	Slots slots;
	const SlotSpan span = slots.reserve(3);
	CHECK(slots.bounds().empty());
	slots.write(span, 0, quad_at(10.0f, 20.0f));
	slots.write(span, 1, quad_at(-4.0f, 50.0f));
	CHECK(slots.bounds_grew());
	CHECK(slots.bounds().left == -4.0f);
	CHECK(slots.bounds().top == 20.0f);
	CHECK(slots.bounds().right == 17.0f);
	CHECK(slots.bounds().bottom == 61.0f);
	slots.flushed();
	slots.clear(span);
	slots.write(span, 2, quad_at(0.0f, 30.0f)); // inside them already
	CHECK_FALSE(slots.bounds_grew());
}
