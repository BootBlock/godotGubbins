#include "core/draw/graph_strip.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string_name.hpp>

namespace gubbins::draw {

namespace {

/// The graphs' one shader: each fragment reads the samples its column spans (the largest of them, so a spike narrower
/// than a pixel still shows), and draws the series as lines over a filled area, or stacked, with the budget line and
/// the grid. Samples are a texture of one row a series, NaN a gap.
constexpr const char *GRAPH_SHADER = R"(shader_type canvas_item;
render_mode unshaded;

uniform sampler2D samples : filter_nearest, repeat_disable;
uniform int series_count = 1;
uniform bool stacked = false;
uniform float top = 1.0;
uniform float budget = -1.0;
uniform float grid_step = 0.0;
uniform vec2 size_px = vec2(1.0);
uniform vec4 series_colours[3] : source_color;
uniform vec4 fill_colour : source_color;
uniform vec4 budget_colour : source_color;
uniform vec4 grid_colour : source_color;
uniform vec4 background_colour : source_color;

const float LINE_PX = 1.5;

// The largest sample of series s over columns [first, last], or -1 when every one is a gap (no sample is negative).
float span_peak(int s, int first, int last) {
	float peak = -1.0;
	for (int column = first; column <= last; column++) {
		float value = texelFetch(samples, ivec2(column, s), 0).r;
		if (!isnan(value)) {
			peak = max(peak, value);
		}
	}
	return peak;
}

void fragment() {
	int width = textureSize(samples, 0).x;
	float per_px = float(width) / size_px.x;
	int first = clamp(int(floor(UV.x * float(width))), 0, width - 1);
	int last = clamp(int(ceil((UV.x * size_px.x + 1.0) * per_px)) - 1, first, min(first + 7, width - 1));
	float height_px = (1.0 - UV.y) * size_px.y;
	float px_per_unit = size_px.y / max(top, 1e-6);
	vec4 colour = background_colour;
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

godot::RID &shared_shader() {
	static godot::RID shader;
	return shader;
}

int &shared_shader_users() {
	static int users = 0;
	return users;
}

godot::RID acquire_shader() {
	if (shared_shader_users()++ == 0) {
		godot::RenderingServer *server = godot::RenderingServer::get_singleton();
		shared_shader() = server->shader_create();
		server->shader_set_code(shared_shader(), GRAPH_SHADER);
	}
	return shared_shader();
}

void release_shader() {
	if (--shared_shader_users() == 0) {
		godot::RenderingServer::get_singleton()->free_rid(shared_shader());
		shared_shader() = godot::RID();
	}
}

constexpr float NOT_A_SAMPLE = std::numeric_limits<float>::quiet_NaN();

} // namespace

GraphStrip::~GraphStrip() {
	reset();
}

GraphStrip::GraphStrip(GraphStrip &&other) noexcept {
	*this = std::move(other);
}

GraphStrip &GraphStrip::operator=(GraphStrip &&other) noexcept {
	if (this != &other) {
		reset();
		item_ = std::move(other.item_);
		renderer_ = other.renderer_;
		size_ = other.size_;
		samples_ = std::move(other.samples_);
		texture_ = std::exchange(other.texture_, godot::RID());
		material_ = std::exchange(other.material_, godot::RID());
		shown_colours_ = other.shown_colours_;
		colours_set_ = std::exchange(other.colours_set_, false);
		points_ = std::move(other.points_);
		colour_ = std::move(other.colour_);
	}
	return *this;
}

void GraphStrip::create(const godot::RID &parent, Renderer renderer) {
	reset();
	renderer_ = renderer;
	item_.create(parent);
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	if (renderer_ == Renderer::SHADER) {
		samples_ = godot::Image::create_empty(SAMPLES, static_cast<std::int32_t>(GraphColours::MAX_SERIES), false,
				godot::Image::FORMAT_RF);
		texture_ = server->texture_2d_create(samples_);
		material_ = server->material_create();
		server->material_set_shader(material_, acquire_shader());
		server->material_set_param(material_, "samples", texture_);
		server->canvas_item_set_material(item_.rid(), material_);
	} else {
		points_.resize(static_cast<int64_t>(SAMPLES) * 2);
		colour_.resize(1);
	}
}

void GraphStrip::release_shader_parts() {
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	if (material_.is_valid()) {
		server->free_rid(material_);
		material_ = godot::RID();
		release_shader();
	}
	if (texture_.is_valid()) {
		server->free_rid(texture_);
		texture_ = godot::RID();
	}
	samples_.unref();
	colours_set_ = false;
}

void GraphStrip::reset() {
	item_.reset();
	release_shader_parts();
	points_.clear();
	colour_.clear();
}

void GraphStrip::draw(const GraphFrame &frame, const GraphColours &colours) {
	if (!item_.exists() || size_.x <= 0.0f || size_.y <= 0.0f) {
		return;
	}
	if (renderer_ == Renderer::SHADER) {
		draw_shader(frame, colours);
	} else {
		draw_polyline(frame, colours);
	}
}

void GraphStrip::draw_shader(const GraphFrame &frame, const GraphColours &colours) {
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	// Each series right-aligned in its row, the columns before its oldest sample gaps.
	float *texels = reinterpret_cast<float *>(samples_->ptrw());
	for (std::size_t row = 0; row < frame.series_count; ++row) {
		float *out = texels + row * static_cast<std::size_t>(SAMPLES);
		const logic::FixedRing &ring = *frame.series[row];
		const std::size_t held = std::min(ring.count(), static_cast<std::size_t>(SAMPLES));
		const std::size_t empty = static_cast<std::size_t>(SAMPLES) - held;
		std::fill(out, out + empty, NOT_A_SAMPLE);
		for (std::size_t index = 0; index < held; ++index) {
			out[empty + index] = ring.at(ring.count() - held + index);
		}
	}
	server->texture_2d_update(texture_, samples_, 0);
	server->material_set_param(material_, "series_count", static_cast<int64_t>(frame.series_count));
	server->material_set_param(material_, "stacked", frame.stacked);
	server->material_set_param(material_, "top", frame.top);
	server->material_set_param(material_, "budget", std::isnan(frame.budget) ? -1.0f : frame.budget);
	server->material_set_param(material_, "grid_step", frame.grid_step);
	server->material_set_param(material_, "size_px", size_);
	if (!colours_set_ || colours != shown_colours_) {
		godot::PackedColorArray series;
		for (const godot::Color &colour : colours.series) {
			series.push_back(colour);
		}
		server->material_set_param(material_, "series_colours", series);
		server->material_set_param(material_, "fill_colour", colours.fill);
		server->material_set_param(material_, "budget_colour", colours.budget);
		server->material_set_param(material_, "grid_colour", colours.grid);
		server->material_set_param(material_, "background_colour", colours.background);
		shown_colours_ = colours;
		colours_set_ = true;
	}
	server->canvas_item_clear(item_.rid());
	server->canvas_item_add_texture_rect(item_.rid(), godot::Rect2(godot::Vector2(), size_), texture_);
}

void GraphStrip::draw_polyline(const GraphFrame &frame, const GraphColours &colours) {
	godot::RenderingServer *server = godot::RenderingServer::get_singleton();
	const godot::RID &item = item_.rid();
	server->canvas_item_clear(item);
	server->canvas_item_add_rect(item, godot::Rect2(godot::Vector2(), size_), colours.background);
	const float per_unit = size_.y / std::max(frame.top, 1e-6f);
	if (frame.grid_step > 0.0f) {
		for (float value = frame.grid_step; value < frame.top; value += frame.grid_step) {
			const float y = size_.y - value * per_unit;
			server->canvas_item_add_line(item, godot::Vector2(0.0f, y), godot::Vector2(size_.x, y), colours.grid);
		}
	}
	const float step = size_.x / static_cast<float>(SAMPLES - 1);
	// A stacked series is drawn at the running sum of the series below it.
	for (std::size_t row = 0; row < frame.series_count; ++row) {
		const logic::FixedRing &ring = *frame.series[row];
		const std::size_t held = std::min(ring.count(), static_cast<std::size_t>(SAMPLES));
		const std::size_t first_column = static_cast<std::size_t>(SAMPLES) - held;
		godot::Vector2 *points = points_.ptrw();
		int64_t written = 0;
		bool has_previous = false;
		godot::Vector2 previous;
		for (std::size_t index = 0; index < held; ++index) {
			float value = ring.at(ring.count() - held + index);
			if (frame.stacked) {
				for (std::size_t below = 0; below < row && !std::isnan(value); ++below) {
					const logic::FixedRing &under = *frame.series[below];
					value += under.at(under.count() - held + index);
				}
			}
			if (std::isnan(value)) {
				has_previous = false;
				continue;
			}
			const godot::Vector2 point(static_cast<float>(first_column + index) * step, size_.y - value * per_unit);
			if (has_previous) {
				points[written++] = previous;
				points[written++] = point;
			}
			previous = point;
			has_previous = true;
		}
		if (written > 0) {
			colour_.set(0, colours.series[row]);
			const godot::PackedVector2Array segments = written == points_.size() ? points_ : points_.slice(0, written);
			server->canvas_item_add_multiline(item, segments, colour_, 1.5f);
		}
	}
	if (!std::isnan(frame.budget) && frame.budget > 0.0f) {
		const float y = size_.y - frame.budget * per_unit;
		server->canvas_item_add_line(item, godot::Vector2(0.0f, y), godot::Vector2(size_.x, y), colours.budget, 1.5f);
	}
}

} // namespace gubbins::draw
