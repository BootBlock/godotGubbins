#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/rid.hpp>

#include "core/draw/canvas_item.h"
#include "core/logic/quad_slots.h"

namespace gubbins::draw {

/// The text of a view drawn as glyph quads: one canvas item a glyph texture (a layer), each drawing one 2D multimesh of
/// a shared unit quad, whose instances are the glyphs (a transform that places and sizes the quad, the text's colour,
/// and the glyph's rect in the texture as custom data), through one shared shader that maps the quad onto that rect.
/// However many pieces of text it holds, a layer is one draw whose cost does not grow with its glyphs, and every layer
/// of every view shares one material, so the engine batches them as it can.
///
/// A writer (a `TextCell`) reserves a span of slots in the layer of each texture its glyphs use, writes its quads
/// there when what it shows changes, and gives the spans back when it goes. A layer no writer holds a span in is
/// hidden (so a texture its font has freed is never drawn) and taken for the next new texture, so the layers do not
/// pile up over restyles. The quads are kept on the CPU (`logic::QuadSlots`); `flush` sends a layer whose quads
/// changed in one buffer upload, so a frame in which no text changed sends nothing and allocates nothing.
///
/// The batch's items are children of the parent it is made under, after its background and before anything the view
/// draws with a higher draw index, and take the parent's visibility, clip and transform.
class GlyphBatch {
public:
	/// Where a writer's quads go: a span of slots in one layer.
	struct Span {
		std::uint32_t layer = 0;
		logic::SlotSpan slots;
	};

	GlyphBatch() = default;
	~GlyphBatch();
	// Writers hold its address.
	GlyphBatch(const GlyphBatch &) = delete;
	GlyphBatch &operator=(const GlyphBatch &) = delete;

	/// Makes its layers under `parent` from now on.
	void create(const godot::RID &parent) { parent_ = parent; }
	bool exists() const { return parent_.is_valid(); }
	/// The item its layers are made under, where a writer that cannot batch makes an item of its own.
	const godot::RID &parent() const { return parent_; }

	/// The layer of `texture`: its own, else a hidden one taken for it, else a new one. The layer stays shown (and is
	/// never taken for another texture) until the last span in it is released.
	std::uint32_t layer_of(const godot::RID &texture);
	/// Reserves `count` slots in `layer`, each holding an empty quad.
	Span reserve(std::uint32_t layer, std::uint32_t count);
	/// Empties `span` and frees it for another writer.
	void release(const Span &span);
	/// Writes `quad` into slot `index` of `span`; the same quad again changes nothing.
	void write(const Span &span, std::uint32_t index, const logic::Quad &quad) {
		layers_[span.layer].slots.write(span.slots, index, quad);
	}
	/// Writes empty quads into `span` from slot `index` to its end.
	void clear(const Span &span, std::uint32_t index = 0) { layers_[span.layer].slots.clear(span.slots, index); }

	/// Sends each layer whose quads changed since the last flush; a layer that grew is reallocated first.
	void flush();

	/// The canvas items it draws with: one a layer in use.
	std::size_t item_count() const;

private:
	struct Layer {
		godot::RID texture;
		CanvasItem item;
		godot::RID multimesh;
		logic::QuadSlots<godot::PackedFloat32Array> slots;
		// Hidden once its last span is released, and only then free for another texture.
		bool shown = true;
	};

	/// Points `layer`'s draw at `texture`.
	static void draw_with(Layer &layer, const godot::RID &texture);

	godot::RID parent_;
	std::vector<Layer> layers_;
};

} // namespace gubbins::draw
