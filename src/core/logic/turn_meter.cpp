#include "core/logic/turn_meter.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <utility>

namespace gubbins::logic {

TurnMeter::TurnMeter(Plan plan) :
		plan_(std::move(plan)),
		states_(plan_.settle_frames.size() + 1),
		rounds_(rounds_for(plan_.settle_frames.size() * plan_.figures)),
		sums_(plan_.figures) {
	const std::size_t changes = plan_.settle_frames.size();
	turns_.resize(states_);
	std::iota(turns_.begin(), turns_.end(), std::size_t{ 0 });
	std::vector<std::size_t> order(changes);
	std::iota(order.begin(), order.end(), std::size_t{ 1 });
	std::mt19937 random(plan_.seed);
	turns_.reserve(states_ + rounds_ * changes * 2 + 1);
	turns_.push_back(0);
	for (std::size_t round = 0; round < rounds_; ++round) {
		// Not `std::shuffle`, whose order is another one with each standard library.
		for (std::size_t left = order.size(); left > 1; --left) {
			std::swap(order[left - 1], order[random() % left]);
		}
		for (const std::size_t state : order) {
			turns_.push_back(state);
			turns_.push_back(0);
		}
	}
	constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();
	halves_.assign(turns_.size() * plan_.figures, { NOT_MEASURED, NOT_MEASURED });
}

std::size_t TurnMeter::settle_of(std::size_t state) const {
	// The original settles as long as the change before it: what that one left behind must go.
	const std::size_t changed = state != 0 ? state : turn_ > 0 && turn_ < turns_.size() ? turns_[turn_ - 1] : 0;
	return changed == 0 ? STILL_FRAMES : plan_.settle_frames[changed - 1];
}

std::size_t TurnMeter::expected_frames() const {
	std::size_t prepared = STILL_FRAMES;
	std::size_t settled = 0;
	for (const std::size_t settle : plan_.settle_frames) {
		prepared += std::max(STILL_FRAMES, settle);
		settled += settle;
	}
	const std::size_t first = plan_.settle_frames.empty() ? STILL_FRAMES : plan_.settle_frames.back();
	return prepared + first + rounds_ * settled * 2 + (turns_.size() - states_) * COUNTED_FRAMES;
}

std::size_t TurnMeter::left_frames() const {
	const double left = static_cast<double>(turns_.size() - turn_) / static_cast<double>(turns_.size());
	return static_cast<std::size_t>(std::ceil(left * static_cast<double>(expected_frames())));
}

void TurnMeter::begin_turn() {
	frame_ = 0;
	still_ = 0;
	std::fill(sums_.begin(), sums_.end(), std::array<double, 2>{});
}

void TurnMeter::end_turn() {
	++turn_;
	repeated_ = 0;
	begin_turn();
}

bool TurnMeter::prepare(bool has_compiled) {
	still_ = has_compiled ? 0 : still_ + 1;
	if (still_ >= std::max(STILL_FRAMES, settle_of(state()))) {
		end_turn();
		return true;
	}
	if (frame_ >= MOST_PREPARED) {
		problem_ = "The renderer still compiles after " + std::to_string(MOST_PREPARED) + " frames.";
	}
	return false;
}

bool TurnMeter::on_frame(std::span<const double> figures, std::uint64_t compilations) {
	if (is_done() || !problem_.empty()) {
		return false;
	}
	const bool has_compiled = compilations_.has_value() && *compilations_ != compilations;
	compilations_ = compilations;
	++frame_;
	if (is_preparing()) {
		return prepare(has_compiled);
	}
	if (has_compiled) {
		if (++repeated_ > MOST_REPEATED) {
			problem_ = "The renderer compiled in " + std::to_string(MOST_REPEATED + 1) + " turns in a row.";
		}
		begin_turn();
		return false;
	}
	const std::size_t settle = settle_of(state());
	if (frame_ <= settle) {
		return false;
	}
	const std::size_t half = frame_ - settle <= HALF_FRAMES ? 0 : 1;
	for (std::size_t figure = 0; figure < plan_.figures; ++figure) {
		sums_[figure][half] += figures[figure];
	}
	if (frame_ < settle + COUNTED_FRAMES) {
		return false;
	}
	for (std::size_t figure = 0; figure < plan_.figures; ++figure) {
		const std::array<double, 2> &sums = sums_[figure];
		halves_[turn_ * plan_.figures + figure] = { sums[0] / static_cast<double>(HALF_FRAMES), sums[1] / static_cast<double>(HALF_FRAMES) };
	}
	end_turn();
	return true;
}

std::vector<double> TurnMeter::differences(std::size_t change, std::size_t figure) const {
	std::vector<double> found;
	found.reserve(rounds_);
	for (std::size_t turn = states_; turn < turn_; ++turn) {
		if (turns_[turn] != change + 1 || turn + 1 >= turn_) {
			continue;
		}
		const double difference = mean(turn, figure) - (halves(turn - 1, figure)[1] + halves(turn + 1, figure)[0]) / 2.0;
		if (std::isnan(difference)) {
			return {};
		}
		found.push_back(difference);
	}
	return found;
}

double TurnMeter::original(std::size_t figure) const {
	double sum = 0.0;
	std::size_t count = 0;
	for (std::size_t turn = states_; turn < turn_; ++turn) {
		if (turns_[turn] == 0) {
			sum += mean(turn, figure);
			++count;
		}
	}
	return count == 0 ? std::numeric_limits<double>::quiet_NaN() : sum / static_cast<double>(count);
}

std::vector<std::vector<TurnCost>> TurnMeter::costs() const {
	const std::size_t changes = states_ - 1;
	std::vector<std::vector<TurnCost>> costs(changes, std::vector<TurnCost>(plan_.figures));
	std::vector<double> chances;
	std::vector<TurnCost *> tested;
	for (std::size_t change = 0; change < changes; ++change) {
		for (std::size_t figure = 0; figure < plan_.figures; ++figure) {
			TurnCost &cost = costs[change][figure];
			cost.original = original(figure);
			const std::vector<double> differences_now = differences(change, figure);
			if (std::all_of(differences_now.begin(), differences_now.end(), [](double difference) { return difference == 0.0; })) {
				// No clock gives the same time in every frame, so this is an old one that nobody renewed. Also without any.
				continue;
			}
			cost.cost = centre_of(differences_now);
			if (cost.cost.has_value()) {
				chances.push_back(signed_rank_p(differences_now));
				tested.push_back(&cost);
			}
		}
	}
	const std::vector<double> corrected = holm(chances);
	for (std::size_t index = 0; index < tested.size(); ++index) {
		tested[index]->is_clear = corrected[index] <= SIGNIFICANCE;
	}
	return costs;
}

} // namespace gubbins::logic
