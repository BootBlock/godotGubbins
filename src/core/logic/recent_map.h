#pragma once

#include <cstddef>
#include <unordered_map>
#include <utility>

namespace gubbins::logic {

/// A map that keeps what was asked for of late, for answers that take long to work out and that some other time may need
/// again. It holds two generations of at most `limit` entries each: an entry that is asked for moves into the young one, and
/// when that one is full it becomes the old one, whose entries go. So an entry outlives at least the next `limit` entries
/// that are added, the map never holds more than two times `limit`, and neither a find nor an insert walks the map.
template <class Key, class Value, class Hash>
class RecentMap {
public:
	explicit RecentMap(std::size_t limit) :
			limit_(limit > 0 ? limit : 1) {}

	/// The value of `key`, or null. It stays where it is while the entry lives.
	const Value *find(const Key &key) {
		if (const auto held = young_.find(key); held != young_.end()) {
			return &held->second;
		}
		const auto held = old_.find(key);
		if (held == old_.end()) {
			return nullptr;
		}
		auto node = old_.extract(held);
		make_room();
		return &young_.insert(std::move(node)).position->second;
	}

	/// Keeps `value` for `key`, which it did not hold.
	const Value &insert(Key key, Value value) {
		make_room();
		return young_.insert_or_assign(std::move(key), std::move(value)).first->second;
	}

	/// How many entries it holds.
	std::size_t size() const { return young_.size() + old_.size(); }

	void clear() {
		young_.clear();
		old_.clear();
	}

private:
	void make_room() {
		if (young_.size() >= limit_) {
			old_ = std::exchange(young_, {});
		}
	}

	std::size_t limit_;
	std::unordered_map<Key, Value, Hash> young_;
	std::unordered_map<Key, Value, Hash> old_;
};

} // namespace gubbins::logic
