#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>

#include "modules/capture/logic/scope_span.h"

namespace gubbins::capture {

/// The intern table of the cost scopes' names: each name is given an id once, by the key that stands for it (the
/// engine's `StringName` data, which is one for each text), so a scope begun again finds its id with no lock, no
/// allocation and no string compared.
///
/// It holds `MAX_NAMES` names. A name past that is counted under the one shared `OVERFLOW_SCOPE` id, and the first such
/// name is reported (`Interned::first_overflow`). The keys of up to `MAX_KEYS` names, those past the capacity
/// included, are kept for a lookup with no lock. Lookups run on any thread at once, with no lock; the only lock is an
/// intern's, taken the first time a key is begun while the table still keeps new keys. Once `MAX_KEYS` are kept, every
/// key not kept counts under `OVERFLOW_SCOPE` with no lock (`lookup`).
class ScopeNames {
public:
	static constexpr std::size_t MAX_NAMES = SCOPE_IDS - 1;
	static constexpr std::size_t MAX_KEYS = 512;
	/// What an intern found or added.
	struct Interned {
		ScopeId id = OVERFLOW_SCOPE;
		/// Whether the name was added, as `id`.
		bool added = false;
		/// Whether this was the first name past the capacity.
		bool first_overflow = false;
		/// The key's place among the keys kept (below `MAX_KEYS`), or `NO_KEY` where it was not kept.
		std::size_t key_index = NO_KEY;
	};
	static constexpr std::size_t NO_KEY = static_cast<std::size_t>(-1);

	/// The id of `key` (never null), if it is interned: no lock, no allocation.
	std::optional<ScopeId> find(const void *key) const {
		for (std::size_t probe = 0, slot = slot_of(key); probe < SLOTS; ++probe, slot = (slot + 1) & (SLOTS - 1)) {
			const void *held = slots_[slot].key.load(std::memory_order_acquire);
			if (held == key) {
				return slots_[slot].id.load(std::memory_order_relaxed);
			}
			if (held == nullptr) {
				return std::nullopt;
			}
		}
		return std::nullopt;
	}

	/// The id a scope begun under `key` (never null) counts under, with no lock: its own where the key is kept, or
	/// `OVERFLOW_SCOPE` for a key not kept once no more keys are kept; nothing for a new key the table still has room to
	/// keep (`intern` it).
	std::optional<ScopeId> lookup(const void *key) const {
		// Read first: every key published before the table was full is then found below.
		const bool full = keys_.load(std::memory_order_acquire) == MAX_KEYS;
		if (const std::optional<ScopeId> found = find(key)) {
			return found;
		}
		return full ? std::optional<ScopeId>(OVERFLOW_SCOPE) : std::nullopt;
	}

	/// The id of `key` (never null), interning it if it is new. `keep(const Interned &)` is called, under the table's
	/// lock, before any other thread can find a key it adds, so its caller keeps what the key stands for alive.
	template <typename Keep>
	Interned intern(const void *key, Keep &&keep) {
		const std::lock_guard<std::mutex> lock(mutex_);
		Interned interned;
		if (const std::optional<ScopeId> found = find(key)) {
			interned.id = *found;
			return interned;
		}
		const std::size_t names = names_.load(std::memory_order_relaxed);
		if (names < MAX_NAMES) {
			interned.id = static_cast<ScopeId>(names);
			interned.added = true;
		} else {
			interned.first_overflow = !overflowed_;
			overflowed_ = true;
		}
		const std::size_t keys = keys_.load(std::memory_order_relaxed);
		if (keys < MAX_KEYS) {
			interned.key_index = keys;
		}
		keep(interned);
		if (interned.key_index != NO_KEY) {
			std::size_t slot = slot_of(key);
			while (slots_[slot].key.load(std::memory_order_relaxed) != nullptr) {
				slot = (slot + 1) & (SLOTS - 1);
			}
			slots_[slot].id.store(interned.id, std::memory_order_relaxed);
			slots_[slot].key.store(key, std::memory_order_release);
			// Counted once published, so a `lookup` that reads the table full finds every key kept.
			keys_.store(keys + 1, std::memory_order_release);
		}
		if (interned.added) {
			names_.store(names + 1, std::memory_order_release);
		}
		return interned;
	}

	/// How many names it holds: ids 0 to this, less one, are theirs.
	std::size_t count() const { return names_.load(std::memory_order_acquire); }
	/// Whether a name was ever past its capacity.
	bool overflowed() const {
		const std::lock_guard<std::mutex> lock(mutex_);
		return overflowed_;
	}

private:
	/// Twice the keys kept, so a lookup's run of probes stays short.
	static constexpr std::size_t SLOTS = 2 * MAX_KEYS;

	static std::size_t slot_of(const void *key) {
		std::uint64_t mixed = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(key));
		mixed ^= mixed >> 33;
		mixed *= 0xff51afd7ed558ccdULL;
		mixed ^= mixed >> 33;
		return static_cast<std::size_t>(mixed) & (SLOTS - 1);
	}

	struct Slot {
		std::atomic<const void *> key{ nullptr };
		std::atomic<ScopeId> id{ 0 };
	};
	std::array<Slot, SLOTS> slots_{};
	mutable std::mutex mutex_;
	std::atomic<std::size_t> names_{ 0 };
	/// The keys kept, written under the lock.
	std::atomic<std::size_t> keys_{ 0 };
	bool overflowed_ = false;
};

} // namespace gubbins::capture
