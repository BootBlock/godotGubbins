#include "core/draw/graph_strip.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/vector3.hpp>

#include "core/draw/shared_state.h"

namespace gubbins::draw {

namespace {

/// The graphs' one shader. Each fragment reads the samples its pixel column spans in its graph's layer (a texture array
/// of a layer a graph, a row a series and a last row of marks, NaN a gap) and draws, from the bottom up: a band behind
/// a marked sample, the grid lines, the area under the first series (fading from the fill colour at the line to nothing
/// at the base) or the stacked bands of the slowest frame in the column, the dashed budget line, each series as a line
/// from the column's least to its most sample (joined to the column before, never smoothed), and a dot at the newest
/// value. A graph's own values are instance parameters, so every graph of a view shares the material.
constexpr const char *GRAPH_SHADER = R"(shader_type canvas_item;
render_mode unshaded;

uniform sampler2DArray samples : filter_nearest, repeat_disable;
instance uniform int sample_layer = 0;
instance uniform int series_count = 1;
instance uniform bool stacked = false;
instance uniform float top = 1.0;
instance uniform float budget = 0.0;
instance uniform vec3 grid = vec3(0.0);
instance uniform vec2 size_px = vec2(1.0);
instance uniform int lag = 0;
instance uniform int drawn_at = 0;
uniform int newest_count = 0;
uniform vec4 series_colours[3] : source_color;
uniform vec4 fill_colour : source_color;
uniform vec4 budget_colour : source_color;
uniform vec4 grid_colour : source_color;
uniform vec4 marker_colour : source_color;
uniform float px_scale = 1.0;

const int MARK_ROW = 3;
const int MOST_PER_COLUMN = 32;
const float LINE_PX = 1.5;
const float DOT_RADIUS_PX = 3.0;
const float DASH_PX = 4.0;
const float DASH_GAP_PX = 3.0;
const float STACK_ALPHA = 0.55;

// `above` laid over `under`, neither premultiplied.
vec4 over(vec4 under, vec4 above) {
	float alpha = above.a + under.a * (1.0 - above.a);
	if (alpha <= 0.0) {
		return vec4(0.0);
	}
	return vec4((above.rgb * above.a + under.rgb * under.a * (1.0 - above.a)) / alpha, alpha);
}

float sample_at(int column, int row) {
	return texelFetch(samples, ivec3(column, row, sample_layer), 0).r;
}

// Whether the pixel row centred on `y` lies on a rule `thick` pixels thick at the height `at`, snapped to whole pixels
// so a rule is always crisp.
bool on_rule(float y, float at, float thick) {
	float from = floor(at);
	return y >= from && y < from + thick;
}

// Whether the pixel row centred on `y` lies on the grid line at `value` (0 for none).
bool on_grid(float y, float value, float px_per_unit, float thick) {
	return value > 0.0 && value < top && on_rule(y, value * px_per_unit, thick);
}

// How much of the pixel row centred on `y` the span from `low` to `high` covers, from 0 to 1: the line's anti-aliasing.
float coverage(float y, float low, float high) {
	return clamp(min(y + 0.5, high) - max(y - 0.5, low), 0.0, 1.0);
}

void fragment() {
	// The graph shows `width - lag` samples, scrolled into the held-back newest ones by the samples taken since its
	// draw: one more each frame between two draws, so it moves on smoothly rather than by every sample at once.
	int width = textureSize(samples, 0).x;
	int shown = max(width - lag, 1);
	int shift = clamp(newest_count - drawn_at, 0, lag);
	float per_px = float(shown) / max(size_px.x, 1.0);
	float x_px = UV.x * size_px.x;
	float column = floor(x_px);
	int first = clamp(int(floor(column * per_px)) + shift, 0, width - 1);
	int last = clamp(int(floor((column + 1.0) * per_px)) - 1 + shift, first, min(first + MOST_PER_COLUMN - 1, width - 1));
	float y_px = (1.0 - UV.y) * size_px.y;
	float px_per_unit = size_px.y / max(top, 1e-6);
	float thick = max(1.0, round(px_scale));

	vec4 colour = vec4(0.0);
	for (int c = first; c <= last; c++) {
		if (sample_at(c, MARK_ROW) > 0.5) {
			colour = marker_colour;
			break;
		}
	}
	if (on_grid(y_px, grid.x, px_per_unit, thick) || on_grid(y_px, grid.y, px_per_unit, thick) ||
			on_grid(y_px, grid.z, px_per_unit, thick)) {
		colour = over(colour, grid_colour);
	}

	vec4 lines = vec4(0.0);
	if (stacked) {
		// The slowest frame of the column: the sample whose parts sum highest, drawn part on part.
		int pick = -1;
		float most = -1.0;
		for (int c = first; c <= last; c++) {
			float sum = -1.0;
			for (int s = 0; s < series_count; s++) {
				float value = sample_at(c, s);
				if (!isnan(value)) {
					sum = max(sum, 0.0) + value;
				}
			}
			if (sum > most) {
				most = sum;
				pick = c;
			}
		}
		if (pick >= 0) {
			float base = 0.0;
			for (int s = 0; s < series_count; s++) {
				float value = sample_at(pick, s);
				if (isnan(value) || value <= 0.0) {
					continue;
				}
				// A pixel's gap above the band below, and a solid edge on top of each translucent band.
				float low = base * px_per_unit + (base > 0.0 ? thick : 0.0);
				float high = (base + value) * px_per_unit;
				base += value;
				if (y_px >= low && y_px < high) {
					vec4 band = series_colours[s];
					if (y_px < high - thick) {
						band.a *= STACK_ALPHA;
					}
					colour = over(colour, band);
				}
			}
		}
	} else {
		float half_line = LINE_PX * px_scale * 0.5;
		for (int s = 0; s < series_count; s++) {
			float low = 1e30;
			float high = -1.0;
			for (int c = first; c <= last; c++) {
				float value = sample_at(c, s);
				if (!isnan(value)) {
					low = min(low, value);
					high = max(high, value);
				}
			}
			if (high < 0.0) {
				continue;
			}
			if (first > 0) {
				float before = sample_at(first - 1, s);
				if (!isnan(before)) {
					low = min(low, before);
					high = max(high, before);
				}
			}
			float low_px = low * px_per_unit;
			if (s == 0 && y_px < low_px) {
				colour = over(colour, vec4(fill_colour.rgb, fill_colour.a * clamp(y_px / max(low_px, 1.0), 0.0, 1.0)));
			}
			float covered = coverage(y_px, low_px - half_line, high * px_per_unit + half_line);
			if (covered > 0.0) {
				lines = over(lines, vec4(series_colours[s].rgb, series_colours[s].a * covered));
			}
		}
	}

	if (budget > 0.0 && budget <= top && on_rule(y_px, min(budget * px_per_unit, size_px.y - thick), thick) &&
			mod(column, (DASH_PX + DASH_GAP_PX) * px_scale) < DASH_PX * px_scale) {
		colour = over(colour, budget_colour);
	}
	colour = over(colour, lines);

	if (!stacked && series_count > 0) {
		float newest = sample_at(clamp(shown - 1 + shift, 0, width - 1), 0);
		if (!isnan(newest)) {
			float radius = DOT_RADIUS_PX * px_scale;
			vec2 centre = vec2(size_px.x - radius - 0.5, clamp(newest * px_per_unit, radius, size_px.y - radius));
			float on_dot = clamp(radius - length(vec2(x_px, y_px) - centre) + 0.5, 0.0, 1.0);
			colour = over(colour, vec4(series_colours[0].rgb, series_colours[0].a * on_dot));
		}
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
	godot::StringName grid{ "grid" };
	godot::StringName size_px{ "size_px" };
	godot::StringName lag{ "lag" };
	godot::StringName drawn_at{ "drawn_at" };
	godot::StringName newest_count{ "newest_count" };
	godot::StringName series_colours{ "series_colours" };
	godot::StringName fill_colour{ "fill_colour" };
	godot::StringName budget_colour{ "budget_colour" };
	godot::StringName grid_colour{ "grid_colour" };
	godot::StringName marker_colour{ "marker_colour" };
	godot::StringName px_scale{ "px_scale" };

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
static_assert(GraphLook::MAX_SERIES == 3 && GraphMaterial::MARK_ROW == 3,
		"the shader's series_colours and MARK_ROW match the layer's rows");
static_assert(GraphGuides::MAX_GRID == 3, "the shader's grid parameter holds three lines");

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
		send_look();
		send_newest();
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

void GraphMaterial::set_look(const GraphLook &look) {
	if (look_sent_ && look == look_) {
		return;
	}
	look_ = look;
	look_sent_ = false;
	send_look();
}

void GraphMaterial::send_look() {
	if (!material_.is_valid() || look_sent_) {
		return;
	}
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	const GraphShader &names = graph_shader().get();
	godot::PackedColorArray series;
	for (const godot::Color &colour : look_.series) {
		series.push_back(colour);
	}
	server->material_set_param(material_, names.series_colours, series);
	server->material_set_param(material_, names.fill_colour, look_.fill);
	server->material_set_param(material_, names.budget_colour, look_.budget);
	server->material_set_param(material_, names.grid_colour, look_.grid);
	server->material_set_param(material_, names.marker_colour, look_.marker);
	server->material_set_param(material_, names.px_scale, look_.scale);
	look_sent_ = true;
}

bool GraphMaterial::set_newest(std::int64_t newest) {
	constexpr std::int64_t MOST_RELATIVE = std::int64_t{ 1 } << 30;
	newest_ = newest;
	const bool rebase = newest < epoch_ || newest - epoch_ > MOST_RELATIVE;
	if (rebase) {
		epoch_ = newest;
		newest_sent_ = -1;
	}
	send_newest();
	return rebase;
}

void GraphMaterial::send_newest() {
	const std::int64_t relative_newest = relative(newest_);
	if (!material_.is_valid() || relative_newest == newest_sent_) {
		return;
	}
	godot::RenderingServer::get_singleton()->material_set_param(material_, graph_shader().get().newest_count,
			relative_newest);
	newest_sent_ = relative_newest;
}

void GraphMaterial::upload(std::uint32_t layer) {
	godot::RenderingServer::get_singleton()->texture_2d_update(texture_, layers_[layer], static_cast<int32_t>(layer));
}

void GraphStrip::create(const godot::RID &parent, std::int32_t draw_index, GraphMaterial &material,
		std::uint32_t layer) {
	item_.create(parent);
	material_ = &material;
	layer_ = layer;
	shown_series_count_ = -1;
	shown_stacked_ = -1;
	shown_size_ = godot::Vector2(-1.0f, -1.0f);
	shown_top_ = -1.0f;
	guides_sent_ = false;
	drawn_ = false;
	drawn_newest_ = 0;
	lag_ = 0;
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	server->canvas_item_set_draw_index(item_.rid(), draw_index);
	server->canvas_item_set_material(item_.rid(), material.rid());
	server->canvas_item_set_instance_shader_parameter(item_.rid(), graph_shader().get().sample_layer,
			static_cast<int64_t>(layer));
}

void GraphStrip::set_top(float top) {
	if (!item_.exists() || top == shown_top_) {
		return;
	}
	shown_top_ = top;
	godot::RenderingServer::get_singleton()->canvas_item_set_instance_shader_parameter(item_.rid(),
			graph_shader().get().top, top);
}

void GraphStrip::set_guides(const GraphGuides &guides) {
	if (!item_.exists() || (guides_sent_ && guides == shown_guides_)) {
		return;
	}
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	const GraphShader &names = graph_shader().get();
	if (!guides_sent_ || guides.grid != shown_guides_.grid) {
		server->canvas_item_set_instance_shader_parameter(item_.rid(), names.grid,
				godot::Vector3(guides.grid[0], guides.grid[1], guides.grid[2]));
	}
	if (!guides_sent_ || guides.budget != shown_guides_.budget) {
		server->canvas_item_set_instance_shader_parameter(item_.rid(), names.budget, guides.budget);
	}
	shown_guides_ = guides;
	guides_sent_ = true;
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
	if (shown_series_count_ != series_count) {
		server->canvas_item_set_instance_shader_parameter(item, names.series_count, series_count);
		shown_series_count_ = series_count;
	}
	const auto stacked = static_cast<std::int8_t>(frame.stacked ? 1 : 0);
	if (shown_stacked_ != stacked) {
		server->canvas_item_set_instance_shader_parameter(item, names.stacked, frame.stacked);
		shown_stacked_ = stacked;
	}
	if (shown_size_ != size_) {
		server->canvas_item_set_instance_shader_parameter(item, names.size_px, size_);
		// An untextured rect, so every graph batches with the others; it is recorded again only for a new size.
		server->canvas_item_clear(item);
		server->canvas_item_add_rect(item, godot::Rect2(godot::Vector2(), size_), godot::Color(1.0f, 1.0f, 1.0f, 1.0f));
		shown_size_ = size_;
	}
	drawn_ = true;
	// The lag grows to the most samples seen between two draws, plus a quarter for a draw a little late, so the graph
	// always has samples to scroll into; at most a quarter of what it holds.
	const std::int64_t between = drawn_newest_ > 0 ? frame.newest - drawn_newest_ : 0;
	drawn_newest_ = frame.newest;
	constexpr std::int64_t MOST_LAG = GraphMaterial::SAMPLES / 4;
	if (between > lag_) {
		lag_ = static_cast<std::int32_t>(std::min(between + between / 4 + 1, MOST_LAG));
		server->canvas_item_set_instance_shader_parameter(item, names.lag, static_cast<int64_t>(lag_));
	}
	resend_drawn();
}

void GraphStrip::resend_drawn() {
	if (!item_.exists() || !drawn_) {
		return;
	}
	godot::RenderingServer::get_singleton()->canvas_item_set_instance_shader_parameter(item_.rid(),
			graph_shader().get().drawn_at, material_->relative(drawn_newest_));
}

std::int32_t GraphStrip::scroll() const {
	if (!drawn_) {
		return 0;
	}
	return static_cast<std::int32_t>(std::clamp<std::int64_t>(material_->newest() - drawn_newest_, 0, lag_));
}

} // namespace gubbins::draw
