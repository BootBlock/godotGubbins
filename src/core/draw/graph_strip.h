#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "core/draw/canvas_item.h"
#include "core/draw/graph_guides.h"
#include "core/draw/graph_lag.h"
#include "core/gubbins_sampler.h"
#include "core/logic/fixed_ring.h"
#include "core/palettes.h"

namespace gubbins::draw {

/// How a view's graphs look: a colour a series, the band over the room above the budget, the budget line, the grid, and
/// the mark of a sample; and the view's scale, which sizes the lines and the marks.
struct GraphLook {
	static constexpr std::size_t MAX_SERIES = GRAPH_SERIES;
	std::array<godot::Color, MAX_SERIES> series{};
	godot::Color headroom;
	godot::Color budget;
	godot::Color grid;
	godot::Color marker;
	float scale = 1.0f;

	bool operator==(const GraphLook &other) const = default;
};

/// The colour of a word that names a line drawn in `line`: the same one, and opaque where the line lets its ground through.
inline godot::Color word_of_line(const godot::Color &line) {
	return godot::Color(line.r, line.g, line.b, 1.0f);
}

/// What a graph draws at each draw: its series (rings of samples, oldest first, NaN a gap), stacked, and a
/// mark at each marked sample. Its axis and guides change far less often, and are set on their own
/// (`GraphStrip::set_top`, `GraphStrip::set_guides`).
struct GraphFrame {
	std::array<const logic::FixedRing *, GraphLook::MAX_SERIES> series{};
	std::size_t series_count = 0;
	/// The samples marked, each by how many samples before the newest it is (0 the newest); one past what the graph
	/// holds is not drawn.
	std::span<const std::uint32_t> marks;
	/// The times of the whole frames, as long as each series. A mark is a column up to the time of its frame, or to
	/// the top of the graph, so the time that is in no series, such as a wait, is in sight there.
	const logic::FixedRing *whole = nullptr;
	/// How many samples the series had taken when these were read (the sampler's frame count), so the graph can
	/// scroll on by one each frame until it is drawn again.
	std::int64_t newest = 0;
	/// Whether the graph scrolls on between its draws (full motion), or steps once a draw (reduced motion: no lag).
	bool smooth = true;
};

/// The time of the whole frame of the sample `ago` before the newest, and never 0.
float whole_of(const GraphFrame &frame, std::uint32_t ago);

/// The first sample the pixel column `column` of a graph `width_px` wide reads, of the `shown` samples it spreads
/// across its width, `shift` of its held-back samples in: as the graph's shader reads them, so a hit test finds the
/// sample under the pointer that the graph draws there.
inline std::int32_t first_sample_of_column(float column, float width_px, std::int32_t shown, std::int32_t shift) {
	const float per_px = static_cast<float>(shown) / std::max(width_px, 1.0f);
	return static_cast<std::int32_t>(std::floor(column * per_px)) + shift;
}

/// The one material every graph of a view draws with, so the engine draws them in one batch: the samples of every
/// graph in one float texture array (a layer a graph, a texel a sample: the top of each stacked series, and its mark) and
/// the view's graph look.
/// A graph's own values (its layer, series, axis, guides and size) are instance parameters of its item.
class GraphMaterial {
public:
	/// The samples a graph holds: the sampler's history.
	static constexpr std::int32_t SAMPLES = static_cast<std::int32_t>(GubbinsSampler::HISTORY_FRAMES);
	/// The channel of a texel its mark is in (1 at a marked sample, else 0), after the series'.
	static constexpr std::size_t MARK_CHANNEL = GraphLook::MAX_SERIES;

	GraphMaterial() = default;
	~GraphMaterial();
	// Graphs hold its address.
	GraphMaterial(const GraphMaterial &) = delete;
	GraphMaterial &operator=(const GraphMaterial &) = delete;

	/// Holds a layer of samples for each of `count` graphs: a new texture array only when the count changed, none for
	/// 0. The material is made with the first layer.
	void set_layers(std::size_t count);
	/// Draws every graph with `look` (sent only when it changed).
	void set_look(const GraphLook &look);
	const GraphLook &look() const { return look_; }

	const godot::RID &rid() const { return material_; }
	/// The samples of `layer`, to write before `upload`.
	godot::Image &samples(std::uint32_t layer) { return *layers_[layer].ptr(); }
	/// Sends the samples of `layer`, and only them.
	void upload(std::uint32_t layer);

	/// Moves every graph of the view on to `newest` samples taken: one material parameter for the view whatever its
	/// graphs, sent only when it changed, and each graph's shader scrolls by the samples taken since its own draw.
	/// Answers true when the material starts a new epoch (a count relative to the old one would pass 2^30, or the
	/// count went back): each graph then sends its draw's count again (`GraphStrip::resend_drawn`).
	bool set_newest(std::int64_t newest);
	std::int64_t newest() const { return newest_; }
	/// A sample count as the shader holds it: relative to the material's epoch, so it fits a 32-bit int.
	std::int64_t relative(std::int64_t count) const { return count - epoch_; }

private:
	void send_look();
	void send_newest();

	godot::RID material_;
	godot::RID texture_;
	std::vector<godot::Ref<godot::Image>> layers_;
	GraphLook look_{};
	bool look_sent_ = false;
	std::int64_t newest_ = 0;
	std::int64_t epoch_ = 0;
	std::int64_t newest_sent_ = -1;
};

/// A graph in one canvas item of its own, redrawn only when its view asks (at the graph's rate, while it is shown).
///
/// It writes the samples into its layer of the view's `GraphMaterial` and draws one untextured rect whose shader draws
/// everything else (`GRAPH_SHADER`): the series stacked as soft areas, each with an anti-aliased edge of light, through
/// the slowest frame of each few pixels (never a mean: a spike is what a reader looks for), the grid lines, the budget
/// line with a quiet band above it, and a pointer over each marked sample. The CPU cost is a copy of the samples
/// whatever the graph's size, and every graph of the view shares one material and is drawn in one batch.
class GraphStrip {
public:
	/// Makes the graph's item under `parent`, at `draw_index` among its siblings, drawn with `material` from its
	/// `layer` (which outlives the graph).
	void create(const godot::RID &parent, std::int32_t draw_index, GraphMaterial &material, std::uint32_t layer);

	/// Sets the graph's size in pixels; it takes effect at the next `draw`.
	void set_size(const godot::Vector2 &size) { size_ = size; }
	const godot::Vector2 &size() const { return size_; }
	void move_to(const godot::Vector2 &position) { item_.move_to(position); }
	void set_visible(bool visible) {
		if (visible && !visible_) {
			restart();
		}
		visible_ = visible;
		item_.set_visible(visible);
	}
	/// Forgets when it was last drawn, so the samples taken while it was hidden or idle do not grow its lag.
	void restart() {
		drawn_newest_ = 0;
		lag_.reset();
	}
	bool exists() const { return item_.exists(); }

	/// Draws `frame`.
	void draw(const GraphFrame &frame);
	/// Sets the value at the top of its axis (one instance parameter, sent only when it changed), which a view may ease
	/// from one top to the next.
	void set_top(float top);
	/// Sets its grid and budget lines (one instance parameter each, sent only when it changed).
	void set_guides(const GraphGuides &guides);
	/// Sends the samples taken at its last draw again, relative to its material's new epoch.
	void resend_drawn();
	/// How many of the newest samples it holds back. The graph shows its samples `lag` behind the newest, so it has
	/// samples to scroll into, one a frame, until its next draw; a draw that comes later than that holds it at the
	/// newest. Its shader scrolls it by its material's newest count (`GraphMaterial::set_newest`): nothing is
	/// uploaded or recorded again between draws, and nothing is sent for the graph alone.
	std::int32_t lag() const { return lag_.lag(); }
	/// How far it has scrolled into the held-back samples since its last draw, as its shader draws it.
	std::int32_t scroll() const;

private:
	CanvasItem item_;
	GraphMaterial *material_ = nullptr;
	std::uint32_t layer_ = 0;
	godot::Vector2 size_;
	// The instance parameters and the item's rect as last sent, so each sends only when it changed; each starts at a
	// value no graph sends.
	std::int64_t shown_series_count_ = -1;
	godot::Vector2 shown_size_{ -1.0f, -1.0f };
	float shown_top_ = -1.0f;
	GraphGuides shown_guides_{};
	bool guides_sent_ = false;
	/// Whether it has been drawn since it was made: only then does it scroll.
	bool drawn_ = false;
	/// The samples taken when it was last drawn; its lag; and the lag as last sent.
	std::int64_t drawn_newest_ = 0;
	GraphLag lag_{ GraphMaterial::SAMPLES / 4 };
	std::int32_t sent_lag_ = 0;
	bool visible_ = true;
};

} // namespace gubbins::draw
