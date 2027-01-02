#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "core/figures/figure_need.h"
#include "core/figures/windowed_figures.h"
#include "core/logic/drawn_window.h"
#include "core/logic/fixed_ring.h"
#include "core/logic/sampled_frames.h"

namespace gubbins {

/// Figures that somebody reads while the game runs, each with its last values: the watches of an agent, and a script's
/// `GubbinsFigureReader`. The mean time of a part of the frame, and the frames a second, keep every frame. Any other
/// figure keeps one value each `FRAME_INTERVAL_USEC`, for `HISTORY_USEC`. Every room is made as a figure is taken, so a
/// frame allocates nothing. The main thread's.
class LiveFigures {
public:
	static constexpr std::int64_t HISTORY_USEC = 10'000'000;
	/// The most frames it keeps: 10 s at 400 frames a second. A faster game keeps less time.
	static constexpr std::size_t MOST_FRAMES = 4'000;

	/// The ids that `take` knows: the figures with one number, and not the rows that only a board draws.
	static godot::PackedStringArray known_ids();

	/// The slot of the value `id`, or nothing where no value has that id. Each `take` needs one `let_go`. After the last
	/// change of several, call `apply`.
	std::optional<std::uint32_t> take(std::string_view id);
	void let_go(std::uint32_t slot);
	/// Holds what is taken now. Where nothing is, it lets go of everything.
	void apply();
	bool holding() const { return figures_.holding(); }

	/// Once a frame while it holds. Answers whether there are new values.
	bool on_frame(std::int64_t now_usec);
	/// The newest value of each slot, over the time since the one before. NAN for one not measured.
	std::span<const double> values() const { return values_; }
	/// Why the newest value of `slot` is not one of the engine, which gives 0 or an old one there.
	std::optional<Undrawn> why_not_drawn(std::uint32_t slot) const { return why_not_measured(needs_[slot], undrawn()); }
	/// Why the engine did not draw all the time of the newest values.
	std::optional<Undrawn> undrawn() const { return drawn_.why(); }
	const Figure &figure(std::uint32_t slot) const { return figures_.figure(slot); }
	const std::string &id(std::uint32_t slot) const { return figures_.id(slot); }

	struct Samples {
		std::vector<float> values;
		/// The time that they cover.
		double seconds = 0.0;
		/// One for each frame, and not one each `FRAME_INTERVAL_USEC`.
		bool is_every_frame = false;
	};
	/// What `slot` read in the last `last_usec`, for another thread to sum up.
	Samples samples(std::uint32_t slot, std::int64_t last_usec) const;

private:
	static constexpr auto HISTORY_VALUES = static_cast<std::size_t>(HISTORY_USEC / FRAME_INTERVAL_USEC);
	static constexpr auto PARTS = static_cast<std::size_t>(logic::SampledPart::COUNT);

	/// Takes the values that the engine only seems to give.
	void hide_undrawn();
	/// The part of the frame of which `slot` keeps every frame, if it does.
	std::optional<std::size_t> part_of(std::uint32_t slot) const;

	WindowedFigures figures_;
	std::vector<double> values_;
	/// By slot.
	std::vector<FigureNeed> needs_;
	logic::DrawnWindow drawn_;
	/// By slot. Empty for one that keeps every frame.
	std::vector<std::optional<logic::FixedRing>> histories_;
	/// The last frames of each part that a slot reads, and of the whole frame, whose times say how long ago one was.
	std::array<std::optional<logic::FixedRing>, PARTS> frames_;
	std::int64_t frame_seen_ = 0;
	/// The set of figures changed since the last `apply`.
	bool is_changed_ = false;
};

} // namespace gubbins
