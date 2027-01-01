#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <vector>

#include "core/logic/rank_statistics.h"

namespace gubbins::logic {

/// What a change costs in one figure: how far the figure lies above that of the unchanged game.
struct TurnCost {
	/// Nothing where the figure was not measured.
	std::optional<Interval> cost;
	/// Whether the cost is more than chance, with regard to how many were looked at.
	bool is_clear = false;
	/// The mean of the figure in the unchanged game.
	double original = 0.0;
};

/// Measures changes of a running game in turns: the original, a change, the original, the next change. Heat, another
/// program and a scene that moves then reach both sides alike. Before the first round it shows each state once until the
/// renderer compiles nothing more for it. A turn in which it compiles counts for nothing and is repeated.
///
/// An original between two changes counts half for each: its first half for the change before it, the second for the one
/// after. Were all of it in both, two rounds would share its noise, and the tests, which take the rounds as independent,
/// would call chance a cost too often. Both halves lie equally far from their change, so an even drift still cancels out.
///
/// It says which state the game must have (`state`), and takes the figures of each frame (`on_frame`). State 0 is the
/// original, and state n is the change n - 1.
class TurnMeter {
public:
	/// The frames of a turn that count.
	static constexpr std::size_t COUNTED_FRAMES = 20;
	static constexpr std::size_t HALF_FRAMES = COUNTED_FRAMES / 2;
	/// So many frames without a compilation end the preparation of a state.
	static constexpr std::size_t STILL_FRAMES = 10;
	/// The most frames that one state is prepared, and the most times that one turn is repeated.
	static constexpr std::size_t MOST_PREPARED = 600;
	static constexpr std::size_t MOST_REPEATED = 5;

	struct Plan {
		/// By change: the frames after it that do not count, until its time neither falls nor rises.
		std::vector<std::size_t> settle_frames;
		/// The figures that each frame gives.
		std::size_t figures = 1;
		/// For the order of the changes, which is another one in each round.
		std::uint32_t seed = 1;
	};
	explicit TurnMeter(Plan plan);

	std::size_t rounds() const { return rounds_; }
	/// The frames that it needs where no turn is repeated, with a preparation of the usual length.
	std::size_t expected_frames() const;
	/// The frames that are left, of `expected_frames`.
	std::size_t left_frames() const;

	/// What the game must show in the next frame. The original once it is done.
	std::size_t state() const { return is_done() ? 0 : turns_[turn_]; }
	/// Takes a frame in `state`: its figures, NAN for one not measured, and how many pipelines the renderer has compiled
	/// so far. Answers whether the turn is over, and then `state` is that of the next one.
	bool on_frame(std::span<const double> figures, std::uint64_t compilations);
	bool is_done() const { return turn_ >= turns_.size(); }
	/// Why it cannot go on, or empty.
	const std::string &problem() const { return problem_; }

	/// The costs once it is done: for each change, each figure.
	std::vector<std::vector<TurnCost>> costs() const;

	/// Whether the rounds are still to come.
	bool is_preparing() const { return turn_ < states_; }

private:
	std::size_t settle_of(std::size_t state) const;
	bool prepare(bool has_compiled);
	void begin_turn();
	void end_turn();
	/// The means of `figure` in the two halves of the turn `turn`, or NAN.
	const std::array<double, 2> &halves(std::size_t turn, std::size_t figure) const { return halves_[turn * plan_.figures + figure]; }
	/// The mean of `figure` in the turn `turn`, or NAN.
	double mean(std::size_t turn, std::size_t figure) const { return (halves(turn, figure)[0] + halves(turn, figure)[1]) / 2.0; }
	/// For each round, how far the change lies above the halves of the originals next to it. Empty where one is missing.
	std::vector<double> differences(std::size_t change, std::size_t figure) const;
	double original(std::size_t figure) const;

	Plan plan_;
	std::size_t states_;
	std::size_t rounds_;
	/// The state of each turn: first each once as the preparation, then the rounds.
	std::vector<std::size_t> turns_;
	/// By turn and figure.
	std::vector<std::array<double, 2>> halves_;
	/// By figure: the sums of the two halves of the turn that runs.
	std::vector<std::array<double, 2>> sums_;
	std::size_t turn_ = 0;
	std::size_t frame_ = 0;
	std::size_t still_ = 0;
	std::size_t repeated_ = 0;
	std::optional<std::uint64_t> compilations_;
	std::string problem_;
};

} // namespace gubbins::logic
