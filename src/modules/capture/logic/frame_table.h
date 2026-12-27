#pragma once

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/logic/id_set.h"

namespace gubbins::capture {

/// The key of a `FrameTable`: an object's instance id or a call's ordinal, and a second part that tells the keys of one
/// first part apart (a scope's id and what the first part is).
struct FrameKey {
	std::uint64_t first = 0;
	std::uint32_t second = 0;

	bool operator==(const FrameKey &other) const = default;
};

/// A table of keys and a value each, sized once: open addressing with linear probing over a power-of-two table at most
/// half full, so a lookup is short however full it is. A clear forgets every key at once (a slot is in use only while it
/// holds the table's stamp), so a table of one frame's keys is emptied in O(1); one kept across frames is swept of the
/// keys no longer wanted a few slots at a time (`sweep`). It never allocates after it is made. A key past its most keys
/// is refused, never stored.
template <typename Value>
class FrameTable {
public:
	/// What an `insert` found: the key's value (null where the table refused a new key), and whether it was new.
	struct Inserted {
		Value *value = nullptr;
		bool added = false;
	};

	/// A table of at most `keys` keys (at least one) at once.
	explicit FrameTable(std::size_t keys) :
			slots_(std::bit_ceil(std::max<std::size_t>(keys, 1) * 2)), keys_(std::max<std::size_t>(keys, 1)) {}

	/// Forgets every key.
	void clear() {
		size_ = 0;
		if (++stamp_ == 0) {
			// Once in four billion clears the stamp comes round: no slot may hold a stamp the table will use again.
			for (Slot &slot : slots_) {
				slot.stamp = 0;
			}
			stamp_ = 1;
		}
	}

	/// The value of `key`, or null where the table does not hold it.
	const Value *find(const FrameKey &key) const {
		const std::size_t mask = slots_.size() - 1;
		for (std::size_t index = slot_of(key, mask);; index = (index + 1) & mask) {
			const Slot &slot = slots_[index];
			if (slot.stamp != stamp_) {
				return nullptr;
			}
			if (slot.key == key) {
				return &slot.value;
			}
		}
	}

	/// The value of `key`, added (as `Value{}`) where it is new; null where it is new and the table holds its most
	/// keys already.
	Inserted insert(const FrameKey &key) {
		const std::size_t mask = slots_.size() - 1;
		for (std::size_t index = slot_of(key, mask);; index = (index + 1) & mask) {
			Slot &slot = slots_[index];
			if (slot.stamp != stamp_) {
				if (size_ == keys_) {
					return Inserted{};
				}
				slot.stamp = stamp_;
				slot.key = key;
				slot.value = Value{};
				++size_;
				return Inserted{ &slot.value, true };
			}
			if (slot.key == key) {
				return Inserted{ &slot.value, false };
			}
		}
	}

	/// Looks at the next `count` slots (each once a call at most), going on from where the last sweep ended, and drops the
	/// keys there that `gone(const FrameKey &, const Value &)` answers true for. A key dropped counts as a slot looked
	/// at, so the work of a sweep is bounded by `count`.
	template <typename Gone>
	void sweep(std::size_t count, Gone &&gone) {
		for (std::size_t left = std::min(count, slots_.size()); left > 0; --left) {
			const Slot &slot = slots_[hand_];
			if (slot.stamp == stamp_ && gone(slot.key, slot.value)) {
				erase_at(hand_); // The key after it may move here: this slot is looked at again.
			} else {
				hand_ = (hand_ + 1) & (slots_.size() - 1);
			}
		}
	}

	/// Drops every key that `gone(const FrameKey &, const Value &)` answers true for, in time to the whole table.
	template <typename Gone>
	void erase_if(Gone &&gone) {
		for (std::size_t index = 0; index < slots_.size() && size_ > 0;) {
			const Slot &slot = slots_[index];
			if (slot.stamp == stamp_ && gone(slot.key, slot.value)) {
				erase_at(index);
			} else {
				++index;
			}
		}
	}

	std::size_t size() const { return size_; }
	/// The most keys it holds at once.
	std::size_t capacity() const { return keys_; }

private:
	struct Slot {
		FrameKey key;
		std::uint32_t stamp = 0;
		Value value{};
	};

	static std::size_t slot_of(const FrameKey &key, std::size_t mask) {
		return static_cast<std::size_t>(logic::mixed_bits(key.first ^ logic::mixed_bits(key.second))) & mask;
	}

	/// Frees the slot at `hole`, moving back into it each later key of its run that a lookup could no longer reach.
	void erase_at(std::size_t hole) {
		const std::size_t mask = slots_.size() - 1;
		for (std::size_t next = (hole + 1) & mask; slots_[next].stamp == stamp_; next = (next + 1) & mask) {
			if (((next - slot_of(slots_[next].key, mask)) & mask) >= ((next - hole) & mask)) {
				slots_[hole] = slots_[next];
				hole = next;
			}
		}
		slots_[hole].stamp = 0;
		--size_;
	}

	std::vector<Slot> slots_;
	std::size_t keys_;
	std::size_t size_ = 0;
	/// The slot the next sweep starts at.
	std::size_t hand_ = 0;
	/// The stamp of the slots in use; 0 is never one, so a slot never used is free.
	std::uint32_t stamp_ = 1;
};

} // namespace gubbins::capture
