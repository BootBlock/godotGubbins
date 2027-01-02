#include "core/draw/graph_strip.h"

#include <algorithm>
#include <cmath>

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/vector3.hpp>

#include "core/draw/shared_state.h"

namespace gubbins::draw {

namespace {

/// The graphs' one shader. Each fragment reads the samples of the two groups of frames that its pixel lies between in
/// its graph's layer (a texture array of a layer a graph, a texel a frame: the top of each stacked part, and the whole time of a marked frame) and
/// draws, from the bottom up: a quiet band over the room above the budget, the grid lines and the budget line, the parts
/// as soft areas with an edge of light on each, and the marks of the hitches with a pointer at the top.
/// A group is drawn by its slowest frame, never by a mean, so a spike keeps its height; a spike is a column as narrow as its
/// group, so it never looks like a slope of slow frames; and the groups hold still on the
/// frames as the graph scrolls, so the edge never shimmers. A graph's own values are instance parameters, so every graph
/// of a view shares the material.
constexpr const char *GRAPH_SHADER = R"(shader_type canvas_item;
render_mode unshaded;

uniform sampler2DArray samples : filter_nearest, repeat_disable;
instance uniform int sample_layer = 0;
instance uniform int series_count = 1;
instance uniform float top = 1.0;
instance uniform float budget = 0.0;
instance uniform vec3 grid = vec3(0.0);
instance uniform vec2 size_px = vec2(1.0);
instance uniform int lag = 0;
instance uniform int drawn_at = 0;
uniform int newest_count = 0;
uniform vec4 series_colours[3] : source_color;
uniform vec4 headroom_colour : source_color;
uniform vec4 budget_colour : source_color;
uniform vec4 grid_colour : source_color;
uniform vec4 marker_colour : source_color;
uniform float px_scale = 1.0;

const int MOST_PER_GROUP = 64;
const float GROUP_PX = 4.0;
const float LINE_PX = 1.5;
const float GLOW_PX = 7.0;
const float GLOW_ALPHA = 0.28;
const float AREA_ALPHA = 0.5;
const float AREA_FOOT_ALPHA = 0.22;
const float POINTER_PX = 5.0;
const float MARK_ALPHA = 0.3;
// The column of a mark, from the parts up to the time of the whole frame or to the top of the graph.
const float MARK_COLUMN_ALPHA = 0.75;
const float MARK_COLUMN_PX = 3.0;
// From how much on, in pixels and as a share of the lower group, two groups are a step and no slope.
const float STEP_PX = 8.0;
const float STEP_SHARE = 0.5;

// `above` laid over `under`, neither premultiplied.
vec4 over(vec4 under, vec4 above) {
	float alpha = above.a + under.a * (1.0 - above.a);
	if (alpha <= 0.0) {
		return vec4(0.0);
	}
	return vec4((above.rgb * above.a + under.rgb * under.a * (1.0 - above.a)) / alpha, alpha);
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

// The slowest frame of the `count` texels from `from`: the top of each part, below 0 where no frame is, and in `w`
// the longest whole time of its marked frames, or 0.
vec4 slowest(int from, int count, int width) {
	vec4 found = vec4(-1.0, -1.0, -1.0, 0.0);
	float marked = 0.0;
	for (int texel = max(from, 0); texel < min(from + count, width); texel++) {
		vec4 frame = texelFetch(samples, ivec3(texel, 0, sample_layer), 0);
		marked = max(marked, frame.w);
		if (frame.z > found.z) {
			found = frame;
		}
	}
	found.w = marked;
	return found;
}

// How far `x_px` is from the mark of a group whose middle is at `middle_px`. The middle of the newest group can be past the
// edge, and its mark is then at the edge.
float to_mark_at(float x_px, float middle_px) {
	float half_column = MARK_COLUMN_PX * px_scale * 0.5;
	return abs(x_px - clamp(middle_px, half_column, size_px.x - half_column));
}

void fragment() {
	// The graph shows `width - lag` samples, scrolled into the held-back newest ones by the samples taken since its
	// draw: one more each frame between two draws, so it moves on smoothly rather than by every sample at once.
	int width = textureSize(samples, 0).x;
	int shown = max(width - lag, 1);
	int shift = clamp(newest_count - drawn_at, 0, lag);
	float per_px = float(shown) / max(size_px.x, 1.0);
	float x_px = UV.x * size_px.x;
	float y_px = (1.0 - UV.y) * size_px.y;
	float px_per_unit = size_px.y / max(top, 1e-6);
	float thick = max(1.0, round(px_scale));

	// The groups start at multiples of their length in the count of all frames, so a frame never changes its group.
	int group = clamp(int(ceil(per_px * GROUP_PX * px_scale)), 1, MOST_PER_GROUP);
	int offset = (((drawn_at + 1 - width) % group) + group) % group;
	float along = (x_px * per_px + float(shift + offset)) / float(group) - 0.5;
	int left = int(floor(along));
	float share = along - float(left);
	float group_px = float(group) / per_px;
	vec4 before = slowest(left * group - offset, group, width);
	vec4 after = slowest((left + 1) * group - offset, group, width);
	// How far the pixel is from the nearest marked group, in pixels.
	float before_px = x_px - share * group_px;
	float to_before = before.w > 0.0 ? to_mark_at(x_px, before_px) : 1e6;
	float to_after = after.w > 0.0 ? to_mark_at(x_px, before_px + group_px) : 1e6;
	float to_mark = min(to_before, to_after);
	float marked_ms = to_before < to_after ? before.w : after.w;
	bool has_frame = (share < 0.5 ? before.z : after.z) >= 0.0;
	if (before.z < 0.0) {
		before = after;
	} else if (after.z < 0.0) {
		after = before;
	}

	// A group far slower than the one beside it is a column as wide as the group, with upright sides. A slope would tell
	// of frames between the two that nobody measured.
	float cover = 1.0;
	float on_side = 0.0;
	float rise = abs(after.z - before.z);
	if (rise * px_per_unit > STEP_PX * px_scale && rise > STEP_SHARE * min(before.z, after.z)) {
		bool climbs = after.z > before.z;
		vec4 high = climbs ? after : before;
		vec4 low = climbs ? before : after;
		float inside = (climbs ? share - 0.5 : 0.5 - share) * group_px;
		bool in_column = inside > -0.5 && y_px >= low.z * px_per_unit;
		if (in_column) {
			cover = min(inside + 0.5, 1.0);
			on_side = clamp(LINE_PX * px_scale - inside + 0.5, 0.0, 1.0);
		}
		before = in_column || inside > 0.0 ? high : low;
		after = before;
	}

	vec4 colour = vec4(0.0);
	float budget_px = budget * px_per_unit;
	bool has_budget = budget > 0.0 && budget <= top;
	if (has_budget && y_px > budget_px) {
		colour = headroom_colour;
	}
	if (on_grid(y_px, grid.x, px_per_unit, thick) || on_grid(y_px, grid.y, px_per_unit, thick) ||
			on_grid(y_px, grid.z, px_per_unit, thick)) {
		colour = over(colour, grid_colour);
	}
	if (to_mark < thick * 0.5 + 0.25) {
		colour = over(colour, vec4(marker_colour.rgb, marker_colour.a * MARK_ALPHA));
	}

	if (has_frame) {
		float foot = 0.0;
		vec4 edges = vec4(0.0);
		for (int s = 0; s < series_count; s++) {
			float top_px = mix(before[s], after[s], share) * px_per_unit;
			// The distance to the edge square to it, so a steep edge is as thin as a level one.
			float slope = (after[s] - before[s]) * px_per_unit / group_px;
			float off = (y_px - top_px) / sqrt(1.0 + slope * slope);
			float half_line = LINE_PX * px_scale * (s == series_count - 1 ? 0.5 : 0.35);
			if (y_px >= foot && y_px < top_px) {
				float depth = (top_px - y_px) / max(top_px - foot, 1.0);
				colour = over(colour, vec4(series_colours[s].rgb, mix(mix(AREA_ALPHA, AREA_FOOT_ALPHA, depth), 1.0, on_side) * cover));
			}
			if (s == series_count - 1 && off > 0.0) {
				float glow = clamp(1.0 - off / (GLOW_PX * px_scale), 0.0, 1.0);
				colour = over(colour, vec4(series_colours[s].rgb, GLOW_ALPHA * glow * glow * cover));
			}
			float on_edge = clamp(half_line + 0.5 - abs(off), 0.0, 1.0) * step(0.01, top_px - foot);
			edges = over(edges, vec4(series_colours[s].rgb, series_colours[s].a * on_edge * cover));
			foot = top_px;
		}
		if (y_px >= foot && y_px < marked_ms * px_per_unit) {
			float on_column = clamp(MARK_COLUMN_PX * px_scale * 0.5 - to_mark + 0.5, 0.0, 1.0);
			colour = over(colour, vec4(marker_colour.rgb, marker_colour.a * MARK_COLUMN_ALPHA * on_column));
		}
		colour = over(colour, edges);
	}
	// Over the areas, so the budget is in sight where the work passes it.
	if (has_budget && on_rule(y_px, min(budget_px, size_px.y - thick), thick)) {
		colour = over(colour, budget_colour);
	}
	// The pointer of a mark: a small triangle that hangs from the top edge.
	float down = size_px.y - y_px;
	float half_pointer = POINTER_PX * px_scale * 0.8 * (1.0 - down / (POINTER_PX * px_scale));
	float on_pointer = clamp(half_pointer - to_mark + 0.5, 0.0, 1.0) * step(down, POINTER_PX * px_scale);
	COLOR = over(colour, vec4(marker_colour.rgb, marker_colour.a * on_pointer));
}
)";

/// The shader with its parameter names, made once while any graph material uses it: a name made from text on every
/// draw hashes it and takes the engine's name table lock each time.
struct GraphShader {
	godot::RID shader;
	godot::StringName samples{ "samples" };
	godot::StringName sample_layer{ "sample_layer" };
	godot::StringName series_count{ "series_count" };
	godot::StringName top{ "top" };
	godot::StringName budget{ "budget" };
	godot::StringName grid{ "grid" };
	godot::StringName size_px{ "size_px" };
	godot::StringName lag{ "lag" };
	godot::StringName drawn_at{ "drawn_at" };
	godot::StringName newest_count{ "newest_count" };
	godot::StringName series_colours{ "series_colours" };
	godot::StringName headroom_colour{ "headroom_colour" };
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

/// The top of a part where no frame is: below every time.
constexpr float NO_FRAME = -1.0f;
static_assert(GraphLook::MAX_SERIES == 3 && GraphMaterial::MARK_CHANNEL == 3,
		"the shader's series_colours and the channels of a texel match the series");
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
			layer = godot::Image::create_empty(SAMPLES, 1, false, godot::Image::FORMAT_RGBAF);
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
	server->material_set_param(material_, names.headroom_colour, look_.headroom);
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
	shown_size_ = godot::Vector2(-1.0f, -1.0f);
	shown_top_ = -1.0f;
	guides_sent_ = false;
	drawn_ = false;
	drawn_newest_ = 0;
	lag_ = GraphLag(GraphMaterial::SAMPLES / 4);
	sent_lag_ = 0;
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

float whole_of(const GraphFrame &frame, std::uint32_t ago) {
	// Above 0, so that the mark shows also where its time is not known. It is the first operand of `max`, which then drops a NAN.
	constexpr float MARK_ONLY = 1e-6f;
	const bool is_held = frame.whole != nullptr && ago < frame.whole->count();
	return is_held ? std::max(MARK_ONLY, frame.whole->at(frame.whole->count() - 1 - ago)) : MARK_ONLY;
}

void GraphStrip::draw(const GraphFrame &frame) {
	if (!item_.exists() || size_.x <= 0.0f || size_.y <= 0.0f) {
		return;
	}
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	// The newest sample of each series in the last texel, and the texels before the oldest empty. A channel holds the top
	// of its part on those below it; the channels after the last series hold its top too, so the third is always the
	// whole frame's.
	float *texels = reinterpret_cast<float *>(material_->samples(layer_).ptrw());
	constexpr auto SAMPLES = static_cast<std::size_t>(GraphMaterial::SAMPLES);
	constexpr std::size_t CHANNELS = GraphMaterial::MARK_CHANNEL + 1;
	for (std::size_t sample = 0; sample < SAMPLES; ++sample) {
		const std::size_t ago = SAMPLES - 1 - sample;
		float *texel = texels + sample * CHANNELS;
		float sum = NO_FRAME;
		for (std::size_t series = 0; series < GraphLook::MAX_SERIES; ++series) {
			const logic::FixedRing *ring = series < frame.series_count ? frame.series[series] : nullptr;
			const float value = ring != nullptr && ago < ring->count() ? ring->at(ring->count() - 1 - ago) : NO_FRAME;
			// A sample that is not a number fails the test too.
			if (value >= 0.0f) {
				sum = std::max(sum, 0.0f) + value;
			}
			texel[series] = std::max(sum, series > 0 ? texel[series - 1] : NO_FRAME);
		}
		texel[GraphMaterial::MARK_CHANNEL] = 0.0f;
	}
	for (const std::uint32_t ago : frame.marks) {
		if (ago < SAMPLES) {
			texels[(SAMPLES - 1 - ago) * CHANNELS + GraphMaterial::MARK_CHANNEL] = whole_of(frame, ago);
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
	if (shown_size_ != size_) {
		server->canvas_item_set_instance_shader_parameter(item, names.size_px, size_);
		// An untextured rect, so every graph batches with the others; it is recorded again only for a new size.
		server->canvas_item_clear(item);
		server->canvas_item_add_rect(item, godot::Rect2(godot::Vector2(), size_), godot::Color(1.0f, 1.0f, 1.0f, 1.0f));
		shown_size_ = size_;
	}
	drawn_ = true;
	const std::int64_t between = drawn_newest_ > 0 ? frame.newest - drawn_newest_ : 0;
	drawn_newest_ = frame.newest;
	const std::int32_t lag = lag_.drawn(between, frame.smooth);
	if (lag != sent_lag_) {
		sent_lag_ = lag;
		server->canvas_item_set_instance_shader_parameter(item, names.lag, static_cast<int64_t>(lag));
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
	return static_cast<std::int32_t>(std::clamp<std::int64_t>(material_->newest() - drawn_newest_, 0, lag_.lag()));
}

} // namespace gubbins::draw
