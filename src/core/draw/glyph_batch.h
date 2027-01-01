#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/rid.hpp>

#include "core/draw/canvas_item.h"
#include "core/logic/quad_layers.h"
#include "core/logic/quad_slots.h"

namespace gubbins::draw {

class ShapedTexts;

/// The text of a view drawn as glyph quads: one canvas item a glyph texture (a layer), each drawing one 2D multimesh of
/// a shared unit quad, whose instances are the glyphs (a transform that places and sizes the quad, the text's colour,
/// and the glyph's rect in the texture as custom data), through one shared shader that maps the quad onto that rect.
/// However many pieces of text it holds, a layer is one draw whose cost does not grow with its glyphs, and every layer
/// of every view shares one material, so the engine batches them as it can.
///
/// A writer (a `TextCell`) reserves a span of slots for each texture its glyphs use, writes its quads there when what
/// it shows changes, and gives the spans back when it goes. Which layer a texture's span goes into, and which layers
/// are drawn, is `logic::QuadLayers`'s: a layer is shown exactly while it holds a span (so a texture its font has freed
/// is never drawn), and an emptied layer is taken for the next new texture, so the layers do not pile up over restyles.
/// The quads are kept on the CPU (`logic::QuadSlots`); `flush` sends a layer whose quads changed in one buffer upload,
/// so a frame in which no text changed sends nothing and allocates nothing.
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

	/// Makes its layers under `parent` from now on. Its writers take their labels from `texts`, which outlives it.
	void create(const godot::RID &parent, ShapedTexts &texts) {
		parent_ = parent;
		texts_ = &texts;
	}
	bool exists() const { return parent_.is_valid(); }
	/// The item its layers are made under, where a writer that cannot batch makes an item of its own.
	const godot::RID &parent() const { return parent_; }
	/// The shaped texts of its view.
	ShapedTexts &texts() const { return *texts_; }

	/// Reserves `count` slots, each holding an empty quad, in the layer of `texture`.
	Span reserve(const godot::RID &texture, std::uint32_t count);
	/// Empties `span` and frees it for another writer.
	void release(const Span &span);
	/// The texture whose layer `span` is in (the same while the span is held).
	const godot::RID &texture_of(const Span &span) const { return layers_.key(span.layer); }
	/// Writes `quad` into slot `index` of `span`; the same quad again changes nothing.
	void write(const Span &span, std::uint32_t index, const logic::Quad &quad) {
		layers_.slots(span.layer).write(span.slots, index, quad);
	}
	/// Writes empty quads into `span` from slot `index` to its end.
	void clear(const Span &span, std::uint32_t index = 0) { layers_.slots(span.layer).clear(span.slots, index); }

	/// Sends each layer whose quads changed since the last flush; a layer that grew is reallocated first.
	void flush();

	/// The canvas items it draws with: one a layer in use.
	std::size_t item_count() const;

private:
	/// The engine's side of a layer: its item, drawing its multimesh with the layer's texture.
	struct Drawn {
		CanvasItem item;
		godot::RID multimesh;
		// Whether the item is shown, as `show_if_occupied` last set it.
		bool shown = true;
	};

	/// Makes the item and multimesh of a new layer.
	void make_layer();
	/// Points `layer`'s draw at its texture.
	void draw_with_texture(std::uint32_t layer);
	/// Shows `layer` exactly while it holds a span: the one place a layer's visibility is decided, after every
	/// reservation and release.
	void show_if_occupied(std::uint32_t layer);

	godot::RID parent_;
	ShapedTexts *texts_ = nullptr;
	logic::QuadLayers<godot::RID, godot::PackedFloat32Array> layers_;
	// One a layer, in the layers' order.
	std::vector<Drawn> drawn_;
};

} // namespace gubbins::draw
