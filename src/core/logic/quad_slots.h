#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace gubbins::logic {

/// One textured quad of a batch: where it is drawn, in its parent's pixels, its colour, and the rect of the texture it
/// shows, in texture pixels.
struct Quad {
	float x = 0.0f;
	float y = 0.0f;
	float width = 0.0f;
	float height = 0.0f;
	/// Red, green, blue and alpha.
	std::array<float, 4> colour{};
	float source_x = 0.0f;
	float source_y = 0.0f;
	float source_width = 0.0f;
	float source_height = 0.0f;
};

/// The floats one quad takes in a 2D multimesh's buffer: its transform (8), its colour (4) and its custom data (4).
constexpr std::size_t QUAD_FLOATS = 16;

/// Writes `quad` as a 2D multimesh instance of a unit quad: a transform that scales the unit quad to the quad's size
/// and places it (`x.x, y.x, 0, origin.x, x.y, y.y, 0, origin.y`), its colour, and its source rect as the custom data.
inline void encode_quad(const Quad &quad, float *out) {
	const std::array<float, QUAD_FLOATS> floats{ quad.width, 0.0f, 0.0f, quad.x, 0.0f, quad.height, 0.0f, quad.y,
		quad.colour[0], quad.colour[1], quad.colour[2], quad.colour[3], quad.source_x, quad.source_y, quad.source_width,
		quad.source_height };
	std::copy(floats.begin(), floats.end(), out);
}

/// A run of slots a writer reserved: `count` slots from `first`.
struct SlotSpan {
	std::uint32_t first = 0;
	std::uint32_t count = 0;
};

/// The area every quad drawn so far covers, in its parent's pixels.
struct QuadBounds {
	float left = 0.0f;
	float top = 0.0f;
	float right = 0.0f;
	float bottom = 0.0f;

	bool empty() const { return !(right > left && bottom > top); }
};

/// The instance buffer of one batch of quads, kept on the CPU: writers reserve spans of slots in it, write their quads
/// into their own span, and give the span back when they go. A slot no one has written holds an empty quad (a zero
/// transform, which draws nothing), so a batch draws every slot it holds whatever its writers use.
///
/// Spans never overlap: a reservation takes the first free run that fits, else slots at the end, growing the buffer
/// (to at least twice its size) when they run out; growth keeps every slot's floats. A write that changes a quad
/// marks the buffer dirty; one that writes the quad already there does not, so a writer that rewrites its span with
/// what it holds costs a comparison. `flushed` clears the marks once the owner has sent the buffer.
///
/// `Floats` is the storage: a resizable run of floats that keeps its contents when it grows (`resize`, a read-only
/// `ptr` and a writable `ptrw`), such as an engine packed array the owner hands to the rendering server as it is. It
/// is read through `ptr` and written through `ptrw` only when a quad changes, so a copy-on-write array the server still
/// holds is copied only by a change.
template <class Floats>
class QuadSlots {
public:
	/// The fewest slots a buffer grows to.
	static constexpr std::uint32_t MIN_SLOTS = 64;

	/// Reserves `count` slots, each holding an empty quad.
	SlotSpan reserve(std::uint32_t count) {
		if (count == 0) {
			return SlotSpan{};
		}
		for (auto run = free_.begin(); run != free_.end(); ++run) {
			if (run->count >= count) {
				const SlotSpan taken{ run->first, count };
				run->first += count;
				run->count -= count;
				if (run->count == 0) {
					free_.erase(run);
				}
				return taken;
			}
		}
		const SlotSpan taken{ used_, count };
		used_ += count;
		if (used_ > slots_) {
			grow(std::max({ used_, slots_ * 2, MIN_SLOTS }));
		}
		return taken;
	}

	/// Empties the slots of `span` and makes them free for another reservation.
	void release(const SlotSpan &span) {
		if (span.count == 0) {
			return;
		}
		clear(span);
		auto after = std::lower_bound(free_.begin(), free_.end(), span,
				[](const SlotSpan &run, const SlotSpan &held) { return run.first < held.first; });
		SlotSpan merged = span;
		if (after != free_.end() && after->first == merged.first + merged.count) {
			merged.count += after->count;
			after = free_.erase(after);
		}
		if (after != free_.begin() && (after - 1)->first + (after - 1)->count == merged.first) {
			--after;
			after->count += merged.count;
			merged = *after;
			after = free_.erase(after);
		}
		// A free run at the end gives its slots back to the end, so free runs stay few.
		if (merged.first + merged.count == used_) {
			used_ = merged.first;
		} else {
			free_.insert(after, merged);
		}
	}

	/// Writes `quad` into slot `index` of `span` (ignored past the span's end).
	void write(const SlotSpan &span, std::uint32_t index, const Quad &quad) {
		if (index >= span.count) {
			return;
		}
		std::array<float, QUAD_FLOATS> floats{};
		encode_quad(quad, floats.data());
		if (store(span.first + index, floats) && quad.width != 0.0f && quad.height != 0.0f) {
			include(quad);
		}
	}

	/// Writes an empty quad into slot `index` of `span` onwards, to its end.
	void clear(const SlotSpan &span, std::uint32_t index = 0) {
		static constexpr std::array<float, QUAD_FLOATS> EMPTY{};
		for (std::uint32_t slot = index; slot < span.count; ++slot) {
			store(span.first + slot, EMPTY);
		}
	}

	/// The slots the buffer holds, every one drawn.
	std::uint32_t slots() const { return slots_; }
	/// Whether no span is reserved.
	bool empty() const { return used_ == 0; }
	/// The buffer: `QUAD_FLOATS` floats a slot.
	const Floats &floats() const { return floats_; }
	/// Whether a quad changed since the last flush.
	bool dirty() const { return dirty_; }
	/// Whether the buffer grew since the last flush.
	bool grew() const { return grew_; }
	/// Whether the bounds grew since the last flush.
	bool bounds_grew() const { return bounds_grew_; }
	/// Every quad written so far lies inside them. They only grow, so they may cover more than the quads drawn now.
	const QuadBounds &bounds() const { return bounds_; }
	/// Clears the marks once the owner has sent the buffer.
	void flushed() {
		dirty_ = false;
		grew_ = false;
		bounds_grew_ = false;
	}

private:
	/// Writes `floats` into `slot` unless it holds them already; true when it wrote.
	bool store(std::uint32_t slot, const std::array<float, QUAD_FLOATS> &floats) {
		const std::size_t at = static_cast<std::size_t>(slot) * QUAD_FLOATS;
		if (std::equal(floats.begin(), floats.end(), std::as_const(floats_).ptr() + at)) {
			return false;
		}
		std::copy(floats.begin(), floats.end(), floats_.ptrw() + at);
		dirty_ = true;
		return true;
	}

	void include(const Quad &quad) {
		const QuadBounds next = bounds_.empty() ? QuadBounds{ quad.x, quad.y, quad.x + quad.width, quad.y + quad.height } :
												  QuadBounds{ std::min(bounds_.left, quad.x), std::min(bounds_.top, quad.y),
														  std::max(bounds_.right, quad.x + quad.width),
														  std::max(bounds_.bottom, quad.y + quad.height) };
		if (next.left != bounds_.left || next.top != bounds_.top || next.right != bounds_.right ||
				next.bottom != bounds_.bottom) {
			bounds_ = next;
			bounds_grew_ = true;
		}
	}

	void grow(std::uint32_t slots) {
		const std::size_t held = static_cast<std::size_t>(slots_) * QUAD_FLOATS;
		const std::size_t wanted = static_cast<std::size_t>(slots) * QUAD_FLOATS;
		floats_.resize(static_cast<std::int64_t>(wanted));
		// The new slots hold empty quads, whatever the storage leaves in grown memory.
		std::fill(floats_.ptrw() + held, floats_.ptrw() + wanted, 0.0f);
		slots_ = slots;
		grew_ = true;
		dirty_ = true;
	}

	Floats floats_;
	std::uint32_t slots_ = 0;
	// The slots from the start that any span has taken; free runs below it are in `free_`, sorted, none touching.
	std::uint32_t used_ = 0;
	std::vector<SlotSpan> free_;
	QuadBounds bounds_{};
	bool dirty_ = false;
	bool grew_ = false;
	bool bounds_grew_ = false;
};

} // namespace gubbins::logic
