#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace gubbins::logic {

/// What an acquire or a release did to a probe.
enum class ProbeChange : std::uint8_t {
	TURNED_ON, ///< The first holder: the probe is to be turned on.
	TURNED_OFF, ///< The last holder let go: the probe is to be turned off.
	HELD, ///< Another holder still keeps it in the same state.
	UNBALANCED, ///< A release with no holder: a caller's fault, and nothing changes.
};

/// The holders of one probe: the first acquire turns it on, the last matching release turns it off, so two holders
/// never turn it off under each other and a holder that lets go leaves nothing running behind it.
class ProbeCount {
public:
	ProbeChange acquire() { return ++holders_ == 1 ? ProbeChange::TURNED_ON : ProbeChange::HELD; }

	ProbeChange release() {
		if (holders_ == 0) {
			return ProbeChange::UNBALANCED;
		}
		return --holders_ == 0 ? ProbeChange::TURNED_OFF : ProbeChange::HELD;
	}

	bool on() const { return holders_ > 0; }
	std::uint32_t count() const { return holders_; }
	/// Forgets every holder, for a caller that has turned the probe off itself.
	void clear() { holders_ = 0; }

private:
	std::uint32_t holders_ = 0;
};

/// The holders of one probe for each of several keys (a viewport's render-time measurement, by its RID). A key with
/// no holder is not listed. The few keys a game has are searched in a line: no hashing, no node per key. `Key` needs
/// only `==`.
template <typename Key>
class KeyedProbeCounts {
public:
	ProbeChange acquire(const Key &key) {
		const std::size_t index = find(key);
		if (index != npos) {
			return entries_[index].count.acquire();
		}
		entries_.push_back(Entry{ key, ProbeCount{} });
		return entries_.back().count.acquire();
	}

	ProbeChange release(const Key &key) {
		const std::size_t index = find(key);
		if (index == npos) {
			return ProbeChange::UNBALANCED;
		}
		const ProbeChange change = entries_[index].count.release();
		if (change == ProbeChange::TURNED_OFF) {
			entries_[index] = entries_.back();
			entries_.pop_back();
		}
		return change;
	}

	bool on(const Key &key) const { return find(key) != npos; }
	/// How many keys have a holder.
	std::size_t keys_on() const { return entries_.size(); }
	/// The key at `index` (below `keys_on()`).
	const Key &key_at(std::size_t index) const { return entries_[index].key; }
	/// Forgets every holder of every key, for a caller that has turned every probe off itself.
	void clear() { entries_.clear(); }

private:
	static constexpr std::size_t npos = static_cast<std::size_t>(-1);

	std::size_t find(const Key &key) const {
		for (std::size_t index = 0; index < entries_.size(); ++index) {
			if (entries_[index].key == key) {
				return index;
			}
		}
		return npos;
	}

	struct Entry {
		Key key;
		ProbeCount count;
	};
	std::vector<Entry> entries_;
};

} // namespace gubbins::logic
