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

/// A table of one frame's keys and a value each, sized once: open addressing with linear probing over a power-of-two
/// table at most half full, so a lookup is short however full it is. A clear forgets every key at once (a slot is in
/// use only while it holds the table's stamp), so a frame's table is emptied in O(1) and never allocates after it is
/// made. A key past its most keys is refused, never stored.
template <typename Value>
class FrameTable {
public:
	/// What an `insert` found: the key's value (null where the table refused a new key), and whether it was new.
	struct Inserted {
		Value *value = nullptr;
		bool added = false;
	};

	/// A table of at most `keys` keys (at least one) until its next clear.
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

	std::size_t size() const { return size_; }
	/// The most keys it holds between two clears.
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

	std::vector<Slot> slots_;
	std::size_t keys_;
	std::size_t size_ = 0;
	/// The stamp of the slots in use; 0 is never one, so a slot never used is free.
	std::uint32_t stamp_ = 1;
};

} // namespace gubbins::capture
