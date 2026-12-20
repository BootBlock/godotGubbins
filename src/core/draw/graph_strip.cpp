#include "core/draw/graph_strip.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/draw/shared_state.h"

namespace gubbins::draw {

namespace {

/// The graphs' one shader: each fragment reads the samples its column spans in its graph's layer (the largest of them,
/// so a spike narrower than a pixel still shows), and draws the series as lines over a filled area, or stacked, with
/// the budget line, the grid, and a marker under them where a sample its column spans is marked. Samples are a texture
/// array of a layer a graph, a row a series and a last row of marks, NaN a gap. A graph's own values are instance
/// parameters, so every graph shares the material.
constexpr const char *GRAPH_SHADER = R"(shader_type canvas_item;
render_mode unshaded;

uniform sampler2DArray samples : filter_nearest, repeat_disable;
instance uniform int sample_layer = 0;
instance uniform int series_count = 1;
instance uniform bool stacked = false;
instance uniform float top = 1.0;
instance uniform float budget = -1.0;
instance uniform float grid_step = 0.0;
instance uniform vec2 size_px = vec2(1.0);
instance uniform int lag = 0;
instance uniform int scroll = 0;
uniform vec4 series_colours[3] : source_color;
uniform vec4 fill_colour : source_color;
uniform vec4 budget_colour : source_color;
uniform vec4 grid_colour : source_color;
uniform vec4 background_colour : source_color;
uniform vec4 marker_colour : source_color;

const float LINE_PX = 1.5;
const int MARK_ROW = 3;

// The largest sample of series s over columns [first, last], or -1 when every one is a gap (no sample is negative).
float span_peak(int s, int first, int last) {
	float peak = -1.0;
	for (int column = first; column <= last; column++) {
		float value = texelFetch(samples, ivec3(column, s, sample_layer), 0).r;
		if (!isnan(value)) {
			peak = max(peak, value);
		}
	}
	return peak;
}

void fragment() {
	// The graph shows `width - lag` samples, `scroll` of the held-back newest ones in: one more each frame between
	// two draws, so it moves on smoothly rather than by every sample since the last draw at once.
	int width = textureSize(samples, 0).x;
	int shown = max(width - lag, 1);
	int shift = clamp(scroll, 0, lag);
	float per_px = float(shown) / size_px.x;
	int first = clamp(int(floor(UV.x * float(shown))) + shift, 0, width - 1);
	int last = clamp(int(ceil((UV.x * size_px.x + 1.0) * per_px)) - 1 + shift, first, min(first + 7, width - 1));
	float height_px = (1.0 - UV.y) * size_px.y;
	float px_per_unit = size_px.y / max(top, 1e-6);
	vec4 colour = background_colour;
	for (int column = first; column <= last; column++) {
		if (texelFetch(samples, ivec3(column, MARK_ROW, sample_layer), 0).r > 0.5) {
			colour = mix(colour, vec4(marker_colour.rgb, 1.0), marker_colour.a);
			break;
		}
	}
	if (grid_step > 0.0) {
		float from_line = mod(height_px, grid_step * px_per_unit);
		if (from_line < 1.0 && height_px > 1.0) {
			colour = grid_colour;
		}
	}
	if (stacked) {
		float base = 0.0;
		for (int s = 0; s < series_count; s++) {
			float value = span_peak(s, first, last);
			if (value < 0.0) {
				break;
			}
			float upper = base + value;
			if (height_px >= base * px_per_unit && height_px < upper * px_per_unit) {
				colour = series_colours[s];
			}
			base = upper;
		}
	} else {
		for (int s = 0; s < series_count; s++) {
			float value = span_peak(s, first, last);
			if (value < 0.0) {
				continue;
			}
			float before = span_peak(s, max(first - 1, 0), max(first - 1, 0));
			float low = (before < 0.0 ? value : min(value, before)) * px_per_unit - LINE_PX * 0.5;
			float high = (before < 0.0 ? value : max(value, before)) * px_per_unit + LINE_PX * 0.5;
			if (height_px >= low && height_px <= high) {
				colour = series_colours[s];
			} else if (s == 0 && height_px < low) {
				colour = mix(colour, vec4(fill_colour.rgb, 1.0), fill_colour.a);
			}
		}
	}
	if (budget > 0.0 && abs(height_px - budget * px_per_unit) <= LINE_PX * 0.5) {
		colour = budget_colour;
	}
	COLOR = colour;
}
)";

/// The shader with its parameter names, made once while any graph material uses it: a name made from text on every
/// draw hashes it and takes the engine's name table lock each time.
struct GraphShader {
	godot::RID shader;
	godot::StringName samples{ "samples" };
	godot::StringName sample_layer{ "sample_layer" };
	godot::StringName series_count{ "series_count" };
	godot::StringName stacked{ "stacked" };
	godot::StringName top{ "top" };
	godot::StringName budget{ "budget" };
	godot::StringName grid_step{ "grid_step" };
	godot::StringName size_px{ "size_px" };
	godot::StringName lag{ "lag" };
	godot::StringName scroll{ "scroll" };
	godot::StringName series_colours{ "series_colours" };
	godot::StringName fill_colour{ "fill_colour" };
	godot::StringName budget_colour{ "budget_colour" };
	godot::StringName grid_colour{ "grid_colour" };
	godot::StringName background_colour{ "background_colour" };
	godot::StringName marker_colour{ "marker_colour" };

	GraphShader() {
		godot::RenderingServer *server = godot::RenderingServer::get_singleton();
		shader = server->shader_create();
		server->shader_set_code(shader, GRAPH_SHADER);
	}
	~GraphShader() { godot::RenderingServer::get_singleton()->free_rid(shader); }
	GraphShader(const GraphShader &) = delete;
	GraphShader &operator=(const GraphShader &) = delete;
};

SharedState<GraphShader> &graph_shader() {
	static SharedState<GraphShader> shared;
	return shared;
}

constexpr float NOT_A_SAMPLE = std::numeric_limits<float>::quiet_NaN();
static_assert(GraphColours::MAX_SERIES == 3 && GraphMaterial::MARK_ROW == 3,
		"the shader's series_colours and MARK_ROW match the layer's rows");

} // namespace

GraphMaterial::~GraphMaterial() {
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	if (texture_.is_valid()) {
		server->free_rid(texture_);
	}
	if (material_.is_valid()) {
		server->free_rid(material_);
		graph_shader().release();
	}
}

void GraphMaterial::set_layers(std::size_t count) {
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	if (count > 0 && !material_.is_valid()) {
		material_ = server->material_create();
		server->material_set_shader(material_, graph_shader().acquire().shader);
		send_colours();
	}
	if (count == layers_.size()) {
		return;
	}
	if (texture_.is_valid()) {
		server->free_rid(texture_);
		texture_ = godot::RID();
	}
	layers_.resize(count);
	if (count == 0) {
		return;
	}
	godot::TypedArray<godot::Image> images;
	for (godot::Ref<godot::Image> &layer : layers_) {
		if (layer.is_null()) {
			layer = godot::Image::create_empty(SAMPLES, MARK_ROW + 1, false, godot::Image::FORMAT_RF);
		}
		images.push_back(layer);
	}
	texture_ = server->texture_2d_layered_create(images, godot::RenderingServer::TEXTURE_LAYERED_2D_ARRAY);
	server->material_set_param(material_, graph_shader().get().samples, texture_);
}

void GraphMaterial::set_colours(const GraphColours &colours) {
	if (colours_sent_ && colours == colours_) {
		return;
	}
	colours_ = colours;
	colours_sent_ = false;
	send_colours();
}

void GraphMaterial::send_colours() {
	if (!material_.is_valid() || colours_sent_) {
		return;
	}
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	const GraphShader &names = graph_shader().get();
	godot::PackedColorArray series;
	for (const godot::Color &colour : colours_.series) {
		series.push_back(colour);
	}
	server->material_set_param(material_, names.series_colours, series);
	server->material_set_param(material_, names.fill_colour, colours_.fill);
	server->material_set_param(material_, names.budget_colour, colours_.budget);
	server->material_set_param(material_, names.grid_colour, colours_.grid);
	server->material_set_param(material_, names.background_colour, colours_.background);
	server->material_set_param(material_, names.marker_colour, colours_.marker);
	colours_sent_ = true;
}

void GraphMaterial::upload(std::uint32_t layer) {
	godot::RenderingServer::get_singleton()->texture_2d_update(texture_, layers_[layer], static_cast<int32_t>(layer));
}

void GraphStrip::create(const godot::RID &parent, std::int32_t draw_index, GraphMaterial &material,
		std::uint32_t layer) {
	item_.create(parent);
	material_ = &material;
	layer_ = layer;
	shown_ = ShownParams{};
	drawn_newest_ = 0;
	lag_ = 0;
	scroll_ = 0;
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->canvas_item_set_draw_index(item_.rid(), draw_index);
	server->canvas_item_set_material(item_.rid(), material.rid());
	server->canvas_item_set_instance_shader_parameter(item_.rid(), graph_shader().get().sample_layer,
			static_cast<int64_t>(layer));
}

void GraphStrip::draw(const GraphFrame &frame) {
	if (!item_.exists() || size_.x <= 0.0f || size_.y <= 0.0f) {
		return;
	}
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	// Each series right-aligned in its row, the columns before its oldest sample gaps.
	float *texels = reinterpret_cast<float *>(material_->samples(layer_).ptrw());
	constexpr auto SAMPLES = static_cast<std::size_t>(GraphMaterial::SAMPLES);
	for (std::size_t row = 0; row < frame.series_count; ++row) {
		float *out = texels + row * SAMPLES;
		const logic::FixedRing &ring = *frame.series[row];
		const std::size_t held = std::min(ring.count(), SAMPLES);
		const std::size_t empty = SAMPLES - held;
		std::fill(out, out + empty, NOT_A_SAMPLE);
		for (std::size_t index = 0; index < held; ++index) {
			out[empty + index] = ring.at(ring.count() - held + index);
		}
	}
	float *marked = texels + static_cast<std::size_t>(GraphMaterial::MARK_ROW) * SAMPLES;
	std::fill(marked, marked + SAMPLES, 0.0f);
	for (const std::uint32_t ago : frame.marks) {
		if (ago < SAMPLES) {
			marked[SAMPLES - 1 - ago] = 1.0f;
		}
	}
	material_->upload(layer_);
	// Only what changed is sent: most draws move the samples alone.
	const GraphShader &names = graph_shader().get();
	const godot::RID &item = item_.rid();
	const auto series_count = static_cast<int64_t>(frame.series_count);
	const float budget = std::isnan(frame.budget) ? -1.0f : frame.budget;
	if (!shown_.set || shown_.series_count != series_count) {
		server->canvas_item_set_instance_shader_parameter(item, names.series_count, series_count);
	}
	if (!shown_.set || shown_.stacked != frame.stacked) {
		server->canvas_item_set_instance_shader_parameter(item, names.stacked, frame.stacked);
	}
	if (!shown_.set || shown_.top != frame.top) {
		server->canvas_item_set_instance_shader_parameter(item, names.top, frame.top);
	}
	if (!shown_.set || shown_.budget != budget) {
		server->canvas_item_set_instance_shader_parameter(item, names.budget, budget);
	}
	if (!shown_.set || shown_.grid_step != frame.grid_step) {
		server->canvas_item_set_instance_shader_parameter(item, names.grid_step, frame.grid_step);
	}
	if (!shown_.set || shown_.size != size_) {
		server->canvas_item_set_instance_shader_parameter(item, names.size_px, size_);
		// An untextured rect, so every graph batches with the others; it is recorded again only for a new size.
		server->canvas_item_clear(item);
		server->canvas_item_add_rect(item, godot::Rect2(godot::Vector2(), size_), godot::Color(1.0f, 1.0f, 1.0f, 1.0f));
	}
	shown_ = ShownParams{ series_count, frame.stacked, frame.top, budget, frame.grid_step, size_, true };
	// The lag grows to the most samples seen between two draws, plus a quarter for a draw a little late, so the graph
	// always has samples to scroll into; at most a quarter of what it holds.
	const std::int64_t between = drawn_newest_ > 0 ? frame.newest - drawn_newest_ : 0;
	drawn_newest_ = frame.newest;
	constexpr std::int64_t MOST_LAG = GraphMaterial::SAMPLES / 4;
	if (between > lag_) {
		lag_ = static_cast<std::int32_t>(std::min(between + between / 4 + 1, MOST_LAG));
		server->canvas_item_set_instance_shader_parameter(item, names.lag, static_cast<int64_t>(lag_));
	}
	scroll_ = -1;
	scroll_to(frame.newest);
}

void GraphStrip::scroll_to(std::int64_t newest) {
	if (!item_.exists() || !shown_.set) {
		return;
	}
	const auto scroll = static_cast<std::int32_t>(std::clamp<std::int64_t>(newest - drawn_newest_, 0, lag_));
	if (scroll == scroll_) {
		return;
	}
	scroll_ = scroll;
	godot::RenderingServer::get_singleton()->canvas_item_set_instance_shader_parameter(item_.rid(),
			graph_shader().get().scroll, static_cast<int64_t>(scroll_));
}

} // namespace gubbins::draw
