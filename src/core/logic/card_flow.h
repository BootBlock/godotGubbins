#pragma once

#include <algorithm>
#include <cstddef>
#include <span>

namespace gubbins::logic {

/// One block of a page of cards: what it asks for, and where `flow_cards` put it.
struct CardBlock {
	/// The height of the block, and the space above it and below it (none above the first).
	float height = 0.0f;
	float above = 0.0f;
	float below = 0.0f;
	/// The least width that shows the block whole.
	float least_width = 0.0f;
	/// Whether it always takes the whole width.
	bool whole = false;

	float x = 0.0f;
	float y = 0.0f;
	float width = 0.0f;
};

/// Places `blocks` from the top of a page `width` wide and returns the height that they take. Two blocks that follow
/// each other share a line where each fits in half the width and half the width is at least `least_half`, `gap` apart.
/// Every other block takes the whole width, so no line has an empty half.
inline float flow_cards(std::span<CardBlock> blocks, float width, float gap, float least_half) {
	const float half = (width - gap) * 0.5f;
	const auto pairs = [half, least_half](const CardBlock &block) {
		return half >= least_half && !block.whole && block.least_width <= half;
	};
	float y = 0.0f;
	float end = 0.0f;
	for (std::size_t index = 0; index < blocks.size();) {
		CardBlock &first = blocks[index];
		y += index > 0 ? first.above : 0.0f;
		first.x = 0.0f;
		first.y = y;
		first.width = std::max(width, 0.0f);
		float height = first.height;
		float below = first.below;
		++index;
		if (index < blocks.size() && pairs(first) && pairs(blocks[index])) {
			CardBlock &second = blocks[index++];
			first.width = half;
			second.x = half + gap;
			second.y = y;
			second.width = half;
			height = std::max(height, second.height);
			below = std::max(below, second.below);
		}
		end = y + height;
		y = end + below;
	}
	return end;
}

} // namespace gubbins::logic
