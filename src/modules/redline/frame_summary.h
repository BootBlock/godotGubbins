#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/style_box.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/draw/canvas_item.h"
#include "core/draw/glyph_batch.h"
#include "core/draw/text_cell.h"
#include "core/figures/figure_catalogue.h"
#include "core/figures/figure_hold.h"
#include "core/logic/frame_state.h"
#include "core/logic/pace.h"
#include "core/palettes.h"
#include "modules/redline/bar_layer.h"

namespace gubbins {

class GubbinsHost;

/// The first thing that a board says: the time of the frame in large figures, its state in words, and one bar of the
/// frame's budget filled by the parts of its work, with a legend that names them and their values. The colours of the
/// parts are those of the graph of the parts.
class FrameSummary {
public:
	/// How the badge of a state looks.
	struct Badge {
		godot::Ref<godot::StyleBox> box;
		godot::Color text;
	};
	/// How a board wears it: its text styles, its colours, and the badge of each state.
	struct Wear {
		const draw::TextStyle &caption;
		const draw::TextStyle &figure;
		const draw::TextStyle &display;
		const draw::TextStyle &unit;
		const draw::TextStyle &badge;
		const std::array<godot::Color, ROLE_MAX> &colours;
		/// By `logic::FrameState`.
		const std::array<Badge, logic::FRAME_STATES> &badges;
		float scale;
	};
	/// What a reading is judged by.
	struct Judge {
		const logic::Pace &pace;
		double warning_share;
	};

	/// Makes its text in `text`, its bars in `bars` and its badge under `parent`, and declares its figures to `hold`.
	void create(draw::GlyphBatch &text, BarLayer &bars, const godot::RID &parent, FigureHold &hold, const GubbinsHost &host);

	/// The height that it takes.
	static float height(const Wear &wear);
	/// Moves it to `area`, or hides it. How many texts it wrote.
	std::int64_t place(const godot::Rect2 &area, bool in_view, const Wear &wear);
	/// Reads its figures and shows them. How many texts it wrote.
	std::int64_t refresh(const FigureContext &reading, const Judge &judge, const Wear &wear);
	/// The state that it shows, in words, with what it means.
	godot::String state_text() const;
	/// Each text that it cuts or leaves out at its width, whole, one on a line. Empty where it shows all.
	godot::String cut_texts() const;
	/// Whether the draw time that it shows can hold the wait for the screen.
	bool has_wait() const { return has_wait_; }
	/// A diagnostic: adds the colour of each name of its legend to `words`.
	void add_words(godot::Dictionary &words) const;
	/// The canvas items it draws with.
	std::int64_t item_count() const;

private:
	static constexpr std::size_t PARTS = 3;

	struct Judged {
		Figure figure;
		double budget = 0.0;
	};
	/// A name of the legend and the figure under it.
	struct Entry {
		godot::String name;
		/// As much of the name as its column has room for.
		godot::String shown_name;
		draw::TextCell label;
		draw::TextCell value;
		std::size_t swatch = 0;
		/// Its left edge, from that of the summary.
		float x = 0.0f;
	};

	Judged judged(const char *id, FigureHold &hold, const GubbinsHost &host) const;
	std::int64_t show_state(const Wear &wear);
	/// Writes the names of the legend and finds their places. How many texts it wrote.
	std::int64_t place_legend(const Wear &wear);
	void place_time(const Wear &wear);
	void place_bar(const Wear &wear, const logic::Pace &pace);
	void hide_bars();

	Judged mean_;
	Judged slowest_;
	Judged work_;
	Judged rate_;
	std::array<Judged, PARTS> parts_;
	/// The mean time of each part as last read, NAN before.
	std::array<double, PARTS> part_ms_{};

	draw::TextCell caption_;
	draw::TextCell rate_value_;
	draw::TextCell time_;
	draw::TextCell time_unit_;
	draw::TextCell state_;
	draw::TextCell state_detail_;
	/// The parts, then the budget.
	std::array<Entry, PARTS + 1> legend_;
	draw::CanvasItem badge_;
	BarLayer *bars_ = nullptr;
	draw::ShapedTexts *texts_ = nullptr;
	std::size_t track_ = 0;
	std::array<std::size_t, PARTS> fills_{};
	std::size_t budget_mark_ = 0;

	/// The words of each state and what each means, by `logic::FrameState`.
	std::array<godot::String, logic::FRAME_STATES> states_;
	std::array<godot::String, logic::FRAME_STATES> details_;
	logic::FrameState state_shown_ = logic::FrameState::MEASURING;
	/// Whether the time shown has three digits before its point, which leave less room for the state.
	bool is_time_wide_ = false;
	bool is_state_cut_ = false;
	bool has_wait_ = false;
	godot::String caption_text_;
	godot::Rect2 area_;
	bool in_view_ = false;
};

} // namespace gubbins
