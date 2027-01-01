#include "core/logic/graph_scale.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace gubbins::logic {

namespace {

/// A nice value's mantissa and how many grid lines split it into nice steps (0.2, 0.5, 1 or 2 times the power).
struct Mantissa {
	double value;
	std::size_t lines;
};

constexpr std::array<Mantissa, 9> MANTISSAS{ {
		{ 1.0, 5 },
		{ 2.0, 4 },
		{ 2.5, 5 },
		{ 3.0, 3 },
		{ 4.0, 4 },
		{ 5.0, 5 },
		{ 6.0, 3 },
		{ 8.0, 4 },
		{ 10.0, 5 },
} };

float sane_floor(float value) {
	return std::isfinite(value) && value > 0.0f ? value : 1.0f;
}

} // namespace

GraphScale::GraphScale(float floor_value) : floor_(sane_floor(floor_value)) {
	settle(0.0f);
}

GraphScale::Nice GraphScale::nice_of(float value) {
	if (!std::isfinite(value) || !(value > 0.0f)) {
		return Nice{ 0.0f, 0 };
	}
	double power = std::pow(10.0, std::floor(std::log10(static_cast<double>(value))));
	// log10 may land a decade high for a value just under a power of ten; the mantissa of 10 covers one a decade low.
	if (static_cast<float>(power) > value) {
		power /= 10.0;
	}
	for (const Mantissa &mantissa : MANTISSAS) {
		// Compared as floats, so a value that is itself nice (0.1f, say) answers itself.
		const float candidate = static_cast<float>(mantissa.value * power);
		if (candidate >= value) {
			return std::isfinite(candidate) ? Nice{ candidate, mantissa.lines } : Nice{ value, 2 };
		}
	}
	return Nice{ value, 2 };
}

float GraphScale::nice_above(float value) {
	return nice_of(value).value;
}

void GraphScale::settle(float target) {
	const Nice nice = nice_of(std::max(target, floor_));
	top_ = nice.value;
	lines_ = nice.lines;
}

float GraphScale::update(float peak) {
	const float sane = std::isfinite(peak) && peak > 0.0f ? peak : 0.0f;
	const float target = sane * HEADROOM;
	if (target > top_) {
		settle(target);
	} else if (target < top_ * SHRINK_SHARE) {
		const Nice shrunk = nice_of(std::max(target * HEADROOM, floor_));
		if (shrunk.value < top_) {
			top_ = shrunk.value;
			lines_ = shrunk.lines;
		}
	}
	return top_;
}

void GraphScale::set_floor(float floor_value) {
	floor_ = sane_floor(floor_value);
	if (top_ < floor_) {
		settle(floor_);
	}
}

std::size_t GraphScale::grid_lines(float *out, std::size_t capacity) const {
	const std::size_t count = std::min(lines_, capacity);
	for (std::size_t index = 0; index < count; ++index) {
		out[index] = top_ * static_cast<float>(index + 1) / static_cast<float>(lines_);
	}
	return count;
}

} // namespace gubbins::logic
