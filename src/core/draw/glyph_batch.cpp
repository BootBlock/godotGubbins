#include "core/draw/glyph_batch.h"

#include <algorithm>

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/variant/aabb.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector3.hpp>

#include "core/draw/shared_state.h"

namespace gubbins::draw {

namespace {

/// The glyph layers' one shader: each instance's custom data is its glyph's rect in the texture, in pixels, which the
/// unit quad's UV is mapped onto. The fragment is the default one, the texture times the colour, as a texture rect
/// draws.
constexpr const char *GLYPH_SHADER = R"(shader_type canvas_item;

void vertex() {
	UV = (INSTANCE_CUSTOM.xy + UV * INSTANCE_CUSTOM.zw) * TEXTURE_PIXEL_SIZE;
}
)";

/// What every glyph layer shares: the shader, one material of it, and the unit quad each instance scales.
struct GlyphDrawing {
	godot::RID shader;
	godot::RID material;
	godot::RID quad;

	GlyphDrawing() {
		godot::RenderingServer *server = godot::RenderingServer::get_singleton();
		shader = server->shader_create();
		server->shader_set_code(shader, GLYPH_SHADER);
		material = server->material_create();
		server->material_set_shader(material, shader);
		const godot::PackedVector2Array corners({ godot::Vector2(0.0f, 0.0f), godot::Vector2(1.0f, 0.0f),
				godot::Vector2(1.0f, 1.0f), godot::Vector2(0.0f, 1.0f) });
		godot::Array arrays;
		arrays.resize(godot::RenderingServer::ARRAY_MAX);
		arrays[godot::RenderingServer::ARRAY_VERTEX] = corners;
		arrays[godot::RenderingServer::ARRAY_TEX_UV] = corners;
		arrays[godot::RenderingServer::ARRAY_INDEX] = godot::PackedInt32Array({ 0, 1, 2, 0, 2, 3 });
		quad = server->mesh_create();
		server->mesh_add_surface_from_arrays(quad, godot::RenderingServer::PRIMITIVE_TRIANGLES, arrays);
	}

	~GlyphDrawing() {
		godot::RenderingServer *server = godot::RenderingServer::get_singleton();
		server->free_rid(quad);
		server->free_rid(material);
		server->free_rid(shader);
	}

	GlyphDrawing(const GlyphDrawing &) = delete;
	GlyphDrawing &operator=(const GlyphDrawing &) = delete;
};

SharedState<GlyphDrawing> &drawing() {
	static SharedState<GlyphDrawing> shared;
	return shared;
}

} // namespace

GlyphBatch::~GlyphBatch() {
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	for (Layer &layer : layers_) {
		layer.item.reset();
		server->free_rid(layer.multimesh);
		drawing().release();
	}
}

std::uint32_t GlyphBatch::layer_of(const godot::RID &texture) {
	auto found = std::find_if(
			layers_.begin(), layers_.end(), [&texture](const Layer &layer) { return layer.texture == texture; });
	if (found == layers_.end()) {
		found = std::find_if(layers_.begin(), layers_.end(), [](const Layer &layer) { return !layer.shown; });
		if (found != layers_.end()) {
			draw_with(*found, texture);
		}
	}
	if (found != layers_.end()) {
		if (!found->shown) {
			found->item.set_visible(true);
			found->shown = true;
		}
		return static_cast<std::uint32_t>(found - layers_.begin());
	}
	const GlyphDrawing &shared = drawing().acquire();
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	Layer &layer = layers_.emplace_back();
	layer.item.create(parent_);
	layer.multimesh = server->multimesh_create();
	server->multimesh_set_mesh(layer.multimesh, shared.quad);
	server->canvas_item_set_material(layer.item.rid(), shared.material);
	draw_with(layer, texture);
	return static_cast<std::uint32_t>(layers_.size() - 1);
}

void GlyphBatch::draw_with(Layer &layer, const godot::RID &texture) {
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	layer.texture = texture;
	// The multimesh is drawn by reference: its buffer changes in place, and the command is recorded again only for
	// another texture. (A layer's item is never clipped itself, so clearing it loses nothing.)
	server->canvas_item_clear(layer.item.rid());
	server->canvas_item_add_multimesh(layer.item.rid(), layer.multimesh, texture);
}

GlyphBatch::Span GlyphBatch::reserve(std::uint32_t layer, std::uint32_t count) {
	return Span{ layer, layers_[layer].slots.reserve(count) };
}

void GlyphBatch::release(const Span &span) {
	Layer &layer = layers_[span.layer];
	layer.slots.release(span.slots);
	if (layer.slots.empty() && layer.shown) {
		layer.item.set_visible(false);
		layer.shown = false;
	}
}

std::size_t GlyphBatch::item_count() const {
	return static_cast<std::size_t>(
			std::count_if(layers_.begin(), layers_.end(), [](const Layer &layer) { return layer.shown; }));
}

void GlyphBatch::flush() {
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	for (Layer &layer : layers_) {
		logic::QuadSlots<godot::PackedFloat32Array> &slots = layer.slots;
		if (!slots.dirty() && !slots.bounds_grew()) {
			continue;
		}
		if (slots.grew()) {
			server->multimesh_allocate_data(layer.multimesh, static_cast<int64_t>(slots.slots()),
					godot::RenderingServer::MULTIMESH_TRANSFORM_2D, true, true);
		}
		if (slots.grew() || slots.bounds_grew()) {
			// Given, so the server never works the bounds out from the buffer; the item's rect too, since the cull keeps
			// the rect it took when the command was recorded. The depth of 1 keeps the box from ever being the empty one,
			// which the server reads as "none given".
			const logic::QuadBounds &bounds = slots.bounds();
			const godot::Vector2 size(std::max(0.0f, bounds.right - bounds.left), std::max(0.0f, bounds.bottom - bounds.top));
			server->multimesh_set_custom_aabb(layer.multimesh,
					godot::AABB(godot::Vector3(bounds.left, bounds.top, -0.5f), godot::Vector3(size.x, size.y, 1.0f)));
			server->canvas_item_set_custom_rect(layer.item.rid(), true,
					godot::Rect2(godot::Vector2(bounds.left, bounds.top), size));
		}
		server->multimesh_set_buffer(layer.multimesh, slots.floats());
		slots.flushed();
	}
}

} // namespace gubbins::draw
