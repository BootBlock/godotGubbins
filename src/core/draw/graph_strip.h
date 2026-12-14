#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "core/draw/canvas_item.h"
#include "core/logic/fixed_ring.h"

namespace gubbins::draw {

/// The colours a graph is drawn in: one a series, the area under a lone line, the budget line and the grid.
struct GraphColours {
	static constexpr std::size_t MAX_SERIES = 3;
	std::array<godot::Color, MAX_SERIES> series{};
	godot::Color fill;
	godot::Color budget;
	godot::Color grid;
	godot::Color background;

	bool operator==(const GraphColours &other) const = default;
};

/// What a graph draws: its series (rings of samples, oldest first, NaN a gap), stacked or as lines, against a top value
/// and a budget line.
struct GraphFrame {
	std::array<const logic::FixedRing *, GraphColours::MAX_SERIES> series{};
	std::size_t series_count = 0;
	bool stacked = false;
	float top = 1.0f;
	/// The budget line's value, or NaN for none.
	float budget = 0.0f;
	/// The value between two grid lines, or 0 for none.
	float grid_step = 0.0f;
};

/// A graph in one canvas item of its own, redrawn only when its view asks (at the graph's rate, while it is shown).
///
/// It draws one of two ways, compared by a measured spike: SHADER writes the samples into a float texture (one row a
/// series, one texel a sample) and draws one quad whose shader draws the lines, the stacked areas, the budget and the
/// grid, so the CPU cost is a copy of the samples whatever the graph's size; POLYLINE records the lines as one multiline
/// a series from a point array sized once.
class GraphStrip {
public:
	enum class Renderer : std::uint8_t {
		SHADER,
		POLYLINE,
	};

	/// The samples a graph holds: the sampler's history.
	static constexpr std::int32_t SAMPLES = 600;

	GraphStrip() = default;
	~GraphStrip();
	GraphStrip(const GraphStrip &) = delete;
	GraphStrip &operator=(const GraphStrip &) = delete;
	GraphStrip(GraphStrip &&other) noexcept;
	GraphStrip &operator=(GraphStrip &&other) noexcept;

	/// Makes the graph's item under `parent`, drawn by `renderer`.
	void create(const godot::RID &parent, Renderer renderer);
	/// Frees everything the graph holds.
	void reset();

	/// Sets the graph's size in pixels; it takes effect at the next `draw`.
	void set_size(const godot::Vector2 &size) { size_ = size; }
	const godot::Vector2 &size() const { return size_; }
	void move_to(const godot::Vector2 &position) { item_.move_to(position); }
	void set_visible(bool visible) { item_.set_visible(visible); }

	/// Draws `frame` in `colours`.
	void draw(const GraphFrame &frame, const GraphColours &colours);

	Renderer renderer() const { return renderer_; }

private:
	void draw_shader(const GraphFrame &frame, const GraphColours &colours);
	void draw_polyline(const GraphFrame &frame, const GraphColours &colours);
	void release_shader_parts();

	CanvasItem item_;
	Renderer renderer_ = Renderer::SHADER;
	godot::Vector2 size_;

	// SHADER: the samples' image (sized once), its texture and the graph's material.
	godot::Ref<godot::Image> samples_;
	godot::RID texture_;
	godot::RID material_;
	GraphColours shown_colours_{};
	bool colours_set_ = false;
	// The material's parameters and the item's rect as last sent, so a draw sends only what changed.
	struct ShownParams {
		int64_t series_count = 0;
		bool stacked = false;
		float top = 0.0f;
		float budget = 0.0f;
		float grid_step = 0.0f;
		godot::Vector2 size;
		bool set = false;
	};
	ShownParams shown_{};

	// POLYLINE: the segments' points and their one colour, sized once.
	godot::PackedVector2Array points_;
	godot::PackedColorArray colour_;
};

} // namespace gubbins::draw
