#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace gubbins::logic {

/// A set of object ids (an engine object's instance id; 0 is never one), for a walk that must visit each object once
/// however the objects move while it is under way. Open addressing with linear probing over a power-of-two table at
/// most half full. `clear` keeps the table, so a set reused for each walk allocates only when a walk holds more ids
/// than every walk before it.
class IdSet {
public:
	/// Adds `id`; true when it was not in the set. An id of 0 is never added (false).
	bool insert(std::uint64_t id) {
		if (id == EMPTY) {
			return false;
		}
		if ((size_ + 1) * 2 > slots_.size()) {
			grow();
		}
		if (!place(slots_, id)) {
			return false;
		}
		++size_;
		return true;
	}

	/// Whether `id` is in the set.
	bool contains(std::uint64_t id) const {
		if (id == EMPTY || slots_.empty()) {
			return false;
		}
		const std::size_t mask = slots_.size() - 1;
		for (std::size_t index = slot_of(id, mask);; index = (index + 1) & mask) {
			if (slots_[index] == id) {
				return true;
			}
			if (slots_[index] == EMPTY) {
				return false;
			}
		}
	}

	/// Empties the set, keeping its table.
	void clear() {
		if (size_ > 0) {
			std::fill(slots_.begin(), slots_.end(), EMPTY);
			size_ = 0;
		}
	}

	std::size_t size() const { return size_; }
	/// The ids its table holds before it next grows.
	std::size_t capacity() const { return slots_.size() / 2; }

private:
	static constexpr std::uint64_t EMPTY = 0;
	static constexpr std::size_t MIN_SLOTS = 64;

	/// The first slot `id` is looked for in: a 64-bit mix of its bits (an instance id's low bits are a slot of the
	/// engine's own table, its high bits a check), so ids made in a row spread over the table.
	static std::size_t slot_of(std::uint64_t id, std::size_t mask) {
		id ^= id >> 30;
		id *= 0xbf58476d1ce4e5b9ULL;
		id ^= id >> 27;
		id *= 0x94d049bb133111ebULL;
		id ^= id >> 31;
		return static_cast<std::size_t>(id) & mask;
	}

	/// Puts `id` in `slots`; false when it is there already.
	static bool place(std::vector<std::uint64_t> &slots, std::uint64_t id) {
		const std::size_t mask = slots.size() - 1;
		for (std::size_t index = slot_of(id, mask);; index = (index + 1) & mask) {
			if (slots[index] == id) {
				return false;
			}
			if (slots[index] == EMPTY) {
				slots[index] = id;
				return true;
			}
		}
	}

	void grow() {
		std::vector<std::uint64_t> grown(slots_.empty() ? MIN_SLOTS : slots_.size() * 2, EMPTY);
		for (const std::uint64_t id : slots_) {
			if (id != EMPTY) {
				place(grown, id);
			}
		}
		slots_.swap(grown);
	}

	std::vector<std::uint64_t> slots_;
	std::size_t size_ = 0;
};

} // namespace gubbins::logic
