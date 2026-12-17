#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/logic/quad_slots.h"

namespace gubbins::logic {

/// What a reservation did to the layer it went into, for the owner to mirror on the engine's side.
enum class LayerChange : std::uint8_t {
	KEPT, ///< The layer already drew the key.
	MADE, ///< A new layer, made for the key.
	TAKEN, ///< An empty layer of another key, taken for this one.
};

/// The layers of a batch of quads, one a key (a glyph texture), each its own `QuadSlots`. A layer is occupied while it
/// holds a reserved span, and only an occupied layer is drawn (`occupied`, the one test of whether a layer is shown).
///
/// A reservation goes into the layer of its key, else into the first empty layer, which is taken for the key, else into
/// a new one; finding the layer and reserving in it are one step, so a layer chosen for a key is occupied before
/// anything else can take it. An occupied layer is never taken for another key, so a span's layer keeps its key while
/// the span is held, and no two layers have the same key. An emptied layer is taken by the next new key, so the layers
/// do not pile up as keys come and go. A writer that needs a bigger span reserves it before it releases the old one,
/// so its layer never empties in between.
///
/// `Key` needs `==` and copying; `Floats` is as for `QuadSlots`.
template <typename Key, class Floats>
class QuadLayers {
public:
	/// Where a reservation went.
	struct Reserved {
		std::uint32_t layer = 0;
		SlotSpan slots;
		LayerChange change = LayerChange::KEPT;
	};

	/// Reserves `count` slots in the layer of `key`.
	Reserved reserve(const Key &key, std::uint32_t count) {
		Reserved reserved;
		const auto drawing = [&key](const Layer &layer) { return layer.key == key; };
		const auto empty = [](const Layer &layer) { return layer.slots.empty(); };
		auto found = std::find_if(layers_.begin(), layers_.end(), drawing);
		if (found == layers_.end()) {
			found = std::find_if(layers_.begin(), layers_.end(), empty);
			if (found == layers_.end()) {
				layers_.emplace_back();
				found = layers_.end() - 1;
				reserved.change = LayerChange::MADE;
			} else {
				reserved.change = LayerChange::TAKEN;
			}
			found->key = key;
		}
		reserved.layer = static_cast<std::uint32_t>(found - layers_.begin());
		reserved.slots = found->slots.reserve(count);
		return reserved;
	}

	/// Empties `span` of `layer` and frees it for another reservation.
	void release(std::uint32_t layer, const SlotSpan &span) { layers_[layer].slots.release(span); }

	/// Whether `layer` holds a reserved span, and so is drawn.
	bool occupied(std::uint32_t layer) const { return !layers_[layer].slots.empty(); }
	/// The key `layer` draws (kept by an empty layer until another key takes it).
	const Key &key(std::uint32_t layer) const { return layers_[layer].key; }
	QuadSlots<Floats> &slots(std::uint32_t layer) { return layers_[layer].slots; }
	const QuadSlots<Floats> &slots(std::uint32_t layer) const { return layers_[layer].slots; }
	/// The layers made so far, occupied or not.
	std::size_t count() const { return layers_.size(); }

private:
	struct Layer {
		Key key{};
		QuadSlots<Floats> slots;
	};
	std::vector<Layer> layers_;
};

} // namespace gubbins::logic
