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
	for (Drawn &drawn : drawn_) {
		drawn.item.reset();
		server->free_rid(drawn.multimesh);
		drawing().release();
	}
}

GlyphBatch::Span GlyphBatch::reserve(const godot::RID &texture, std::uint32_t count) {
	const auto reserved = layers_.reserve(texture, count);
	if (reserved.change == logic::LayerChange::MADE) {
		make_layer();
	}
	if (reserved.change != logic::LayerChange::KEPT) {
		draw_with_texture(reserved.layer);
	}
	show_if_occupied(reserved.layer);
	return Span{ reserved.layer, reserved.slots };
}

void GlyphBatch::release(const Span &span) {
	layers_.release(span.layer, span.slots);
	show_if_occupied(span.layer);
}

void GlyphBatch::make_layer() {
	const GlyphDrawing &shared = drawing().acquire();
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	Drawn &drawn = drawn_.emplace_back();
	drawn.item.create(parent_);
	drawn.multimesh = server->multimesh_create();
	server->multimesh_set_mesh(drawn.multimesh, shared.quad);
	server->canvas_item_set_material(drawn.item.rid(), shared.material);
}

void GlyphBatch::draw_with_texture(std::uint32_t layer) {
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	const Drawn &drawn = drawn_[layer];
	// The multimesh is drawn by reference: its buffer changes in place, and the command is recorded again only for
	// another texture. (A layer's item is never clipped itself, so clearing it loses nothing.)
	server->canvas_item_clear(drawn.item.rid());
	server->canvas_item_add_multimesh(drawn.item.rid(), drawn.multimesh, layers_.key(layer));
}

void GlyphBatch::show_if_occupied(std::uint32_t layer) {
	Drawn &drawn = drawn_[layer];
	const bool occupied = layers_.occupied(layer);
	if (drawn.shown != occupied) {
		drawn.item.set_visible(occupied);
		drawn.shown = occupied;
	}
}

std::size_t GlyphBatch::item_count() const {
	return static_cast<std::size_t>(
			std::count_if(drawn_.begin(), drawn_.end(), [](const Drawn &drawn) { return drawn.shown; }));
}

void GlyphBatch::flush() {
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	for (std::uint32_t layer = 0; layer < drawn_.size(); ++layer) {
		const Drawn &drawn = drawn_[layer];
		logic::QuadSlots<godot::PackedFloat32Array> &slots = layers_.slots(layer);
		if (!slots.dirty() && !slots.bounds_grew()) {
			continue;
		}
		if (slots.grew()) {
			server->multimesh_allocate_data(drawn.multimesh, static_cast<std::int32_t>(slots.slots()),
					godot::RenderingServer::MULTIMESH_TRANSFORM_2D, true, true);
		}
		if (slots.grew() || slots.bounds_grew()) {
			// Given, so the server never works the bounds out from the buffer; the item's rect too, since the cull keeps
			// the rect it took when the command was recorded. The depth of 1 keeps the box from ever being the empty one,
			// which the server reads as "none given".
			const logic::QuadBounds &bounds = slots.bounds();
			const godot::Vector2 size(std::max(0.0f, bounds.right - bounds.left), std::max(0.0f, bounds.bottom - bounds.top));
			server->multimesh_set_custom_aabb(drawn.multimesh,
					godot::AABB(godot::Vector3(bounds.left, bounds.top, -0.5f), godot::Vector3(size.x, size.y, 1.0f)));
			server->canvas_item_set_custom_rect(drawn.item.rid(), true,
					godot::Rect2(godot::Vector2(bounds.left, bounds.top), size));
		}
		server->multimesh_set_buffer(drawn.multimesh, slots.floats());
		slots.flushed();
	}
}

} // namespace gubbins::draw
