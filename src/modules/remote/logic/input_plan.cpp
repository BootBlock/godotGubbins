#include "modules/remote/logic/input_plan.h"

#include <algorithm>
#include <numeric>
#include <utility>

#include "core/logic/letters.h"

namespace gubbins::remote {

namespace {

std::string lower(std::string_view text) {
	std::string low(text);
	std::transform(low.begin(), low.end(), low.begin(), &logic::fold);
	return low;
}

/// How many letters must change, come or go to make one name of the other.
std::size_t distance(const std::string &one, const std::string &other) {
	std::vector<std::size_t> row(other.size() + 1);
	std::iota(row.begin(), row.end(), std::size_t{ 0 });
	for (std::size_t line = 1; line <= one.size(); ++line) {
		std::size_t corner = std::exchange(row[0], line);
		for (std::size_t at = 1; at <= other.size(); ++at) {
			const std::size_t changed = corner + (one[line - 1] == other[at - 1] ? 0 : 1);
			corner = row[at];
			row[at] = std::min({ changed, row[at] + 1, row[at - 1] + 1 });
		}
	}
	return row[other.size()];
}

} // namespace

InputPlan::InputPlan(std::vector<Entry> entries) :
		entries_(std::move(entries)), progress_(entries_.size()), changed_(entries_.size()) {}

InputPlan::Turn InputPlan::begin_step(std::int64_t process_frame) {
	Turn turn;
	const Moment now{ step_, process_frame };
	bool any_down = false;
	for (std::size_t index = 0; index < next_; ++index) {
		if (progress_[index].state != State::DOWN) {
			continue;
		}
		if (entries_[index].is_wait) {
			any_down = true;
			run_wait(index);
		} else if (progress_[index].ran >= entries_[index].steps && process_frame > changed_[index].process_frame) {
			progress_[index].state = State::UP;
			changed_[index] = now;
			last_up_ = now;
			turn.up.push_back(index);
		} else {
			++progress_[index].ran;
			any_down = true;
		}
	}
	if (!any_down && next_ < entries_.size()) {
		std::size_t end = next_ + 1;
		while (end < entries_.size() && entries_[end].with_last) {
			++end;
		}
		const auto from = [this](std::size_t index) { return entries_.begin() + static_cast<std::ptrdiff_t>(index); };
		if (std::none_of(from(next_), from(end), [&](const Entry &entry) { return rests(entry, process_frame); })) {
			for (; next_ < end; ++next_) {
				progress_[next_] = { State::DOWN, 0 };
				if (entries_[next_].is_wait) {
					run_wait(next_);
					continue;
				}
				progress_[next_].ran = 1;
				changed_[next_] = now;
				turn.down.push_back(next_);
			}
		}
	}
	++step_;
	return turn;
}

void InputPlan::run_wait(std::size_t index) {
	progress_[index].state = ++progress_[index].ran >= entries_[index].steps ? State::UP : State::DOWN;
}

bool InputPlan::rests(const Entry &entry, std::int64_t process_frame) const {
	for (std::size_t index = 0; index < next_; ++index) {
		if (step_ > changed_[index].step && process_frame > changed_[index].process_frame) {
			continue;
		}
		const std::vector<std::string> &used = entries_[index].inputs;
		if (std::any_of(entry.inputs.begin(), entry.inputs.end(), [&used](const std::string &input) { return std::find(used.begin(), used.end(), input) != used.end(); })) {
			return true;
		}
	}
	return false;
}

void InputPlan::refuse(std::size_t index) {
	progress_[index] = { State::REFUSED, 0 };
	std::fill(progress_.begin() + static_cast<std::ptrdiff_t>(index) + 1, progress_.end(), Progress());
	next_ = entries_.size();
}

bool InputPlan::is_over(std::int64_t process_frame) const {
	const bool any_left = next_ < entries_.size() || std::any_of(progress_.begin(), progress_.end(), [](const Progress &one) { return one.state == State::DOWN; });
	return !any_left && (!last_up_.has_value() || (step_ - last_up_->step >= STEPS_AFTER && process_frame > last_up_->process_frame));
}

std::vector<std::size_t> InputPlan::cut() {
	std::vector<std::size_t> down;
	for (std::size_t index = 0; index < progress_.size(); ++index) {
		if (progress_[index].state == State::DOWN) {
			progress_[index].state = State::CUT;
			down.push_back(index);
		}
	}
	next_ = entries_.size();
	return down;
}

std::optional<KeyChord> read_chord(std::string_view text) {
	KeyChord chord;
	for (;;) {
		const std::size_t plus = text.find('+');
		const std::string_view part = text.substr(0, plus);
		if (part.empty()) {
			return std::nullopt;
		}
		if (plus == std::string_view::npos) {
			chord.key = part;
			return chord;
		}
		const std::string name = lower(part);
		if (name == "ctrl" || name == "control") {
			chord.ctrl = true;
		} else if (name == "shift") {
			chord.shift = true;
		} else if (name == "alt") {
			chord.alt = true;
		} else if (name == "meta") {
			chord.meta = true;
		} else {
			return std::nullopt;
		}
		text.remove_prefix(plus + 1);
	}
}

std::vector<std::string> nearest_names(std::string_view name, std::vector<std::string> names, std::size_t most) {
	const std::string wanted = lower(name);
	std::vector<std::pair<std::size_t, std::string>> ranked;
	ranked.reserve(names.size());
	for (std::string &one : names) {
		const std::string low = lower(one);
		// "jump" is nearer to "player_jump" than its number of letters says.
		const bool has_other = !wanted.empty() && !low.empty() && (low.find(wanted) != std::string::npos || wanted.find(low) != std::string::npos);
		ranked.emplace_back(has_other ? 0 : distance(wanted, low), std::move(one));
	}
	std::sort(ranked.begin(), ranked.end());
	ranked.resize(std::min(ranked.size(), most));
	std::vector<std::string> nearest;
	nearest.reserve(ranked.size());
	for (auto &[_, one] : ranked) {
		nearest.push_back(std::move(one));
	}
	return nearest;
}

} // namespace gubbins::remote
