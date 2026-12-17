// Pins QuadLayers, which layer of a glyph batch a texture's span goes into and which layers are drawn. The regressions
// each catches: a layer that holds a span but is not drawn (text that vanishes, such as a label that grew in the only
// layer it held); a layer taken for another texture while it still holds a span (glyphs drawn from the wrong texture);
// an emptied layer that is never reused, so layers pile up over restyles; and two layers made for one texture.
#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/logic/quad_layers.h"

using gubbins::logic::LayerChange;

namespace {

/// The storage the engine's packed array stands for, as in the QuadSlots tests.
struct Floats {
	std::vector<float> values;
	void resize(std::int64_t size) { values.resize(static_cast<std::size_t>(size)); }
	const float *ptr() const { return values.data(); }
	float *ptrw() { return values.data(); }
};

/// Textures stand as numbers.
using Layers = gubbins::logic::QuadLayers<int, Floats>;

} // namespace

TEST_CASE("one texture has one layer, made once") {
	Layers layers;
	const auto first = layers.reserve(7, 4);
	const auto second = layers.reserve(7, 9);
	CHECK(first.change == LayerChange::MADE);
	CHECK(second.change == LayerChange::KEPT);
	CHECK(first.layer == second.layer);
	CHECK(layers.count() == 1);
	CHECK(layers.occupied(first.layer));
}

TEST_CASE("a layer is drawn exactly while it holds a span") {
	Layers layers;
	const auto first = layers.reserve(7, 4);
	const auto second = layers.reserve(7, 4);
	layers.release(first.layer, first.slots);
	CHECK(layers.occupied(first.layer));
	layers.release(second.layer, second.slots);
	CHECK_FALSE(layers.occupied(first.layer));
	// Its texture's next span shows it again, in the same layer.
	const auto again = layers.reserve(7, 4);
	CHECK(again.layer == first.layer);
	CHECK(again.change == LayerChange::KEPT);
	CHECK(layers.occupied(again.layer));
}

TEST_CASE("a span that grows, reserved before the old is given back, keeps its layer drawn and its texture") {
	Layers layers;
	// The only writer in its layer, as a label alone in a texture's layer is.
	const auto old = layers.reserve(7, 3);
	const auto grown = layers.reserve(7, 8);
	layers.release(old.layer, old.slots);
	CHECK(grown.layer == old.layer);
	CHECK(layers.occupied(grown.layer));
	// Another texture then gets a layer of its own, never the grown span's.
	const auto other = layers.reserve(9, 2);
	CHECK(other.layer != grown.layer);
	CHECK(layers.key(grown.layer) == 7);
}

TEST_CASE("an occupied layer is never taken for another texture") {
	Layers layers;
	const auto held = layers.reserve(7, 4);
	const auto other = layers.reserve(9, 4);
	CHECK(other.change == LayerChange::MADE);
	CHECK(other.layer != held.layer);
	CHECK(layers.key(held.layer) == 7);
	CHECK(layers.key(other.layer) == 9);
}

TEST_CASE("an emptied layer is taken by the next new texture, so restyles do not pile layers up") {
	Layers layers;
	auto current = layers.reserve(1, 12);
	for (int texture = 2; texture < 10; ++texture) {
		// A restyle: every span of the old texture given back, then one reserved in the new.
		layers.release(current.layer, current.slots);
		current = layers.reserve(texture, 12);
		CHECK(current.change == LayerChange::TAKEN);
		CHECK(layers.key(current.layer) == texture);
		CHECK(layers.occupied(current.layer));
	}
	CHECK(layers.count() == 1);
}

TEST_CASE("an emptied layer of the texture asked for is kept for it rather than another empty one taken") {
	Layers layers;
	const auto first = layers.reserve(7, 4);
	const auto second = layers.reserve(9, 4);
	layers.release(first.layer, first.slots);
	layers.release(second.layer, second.slots);
	const auto again = layers.reserve(9, 4);
	CHECK(again.layer == second.layer);
	CHECK(again.change == LayerChange::KEPT);
	CHECK(layers.key(first.layer) == 7);
	CHECK_FALSE(layers.occupied(first.layer));
}
