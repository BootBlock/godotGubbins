#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

namespace gubbins::capture {

/// The places of the threads that record cost scopes, a fixed number of them, the first kept for the main thread. A
/// thread takes one on its first scope and gives it back as it ends. A thread refused while every place was taken asks
/// again once a place has been given back since, and only then: until one is, its scopes find it has no place with no
/// lock (`may_ask`), and a refusal is counted each time it asks in vain (`refusals`).
class ThreadPlaces {
public:
	/// What a thread holds: none of the places.
	static constexpr std::size_t NO_PLACE = static_cast<std::size_t>(-1);

	/// A thread's standing, kept by the thread itself: its place, or, while it has none, whether it was refused and the
	/// places given back as it was.
	struct Standing {
		std::size_t place = NO_PLACE;
		bool refused = false;
		std::uint32_t given_back = 0;
	};

	/// `count` places (at least one, the main thread's).
	explicit ThreadPlaces(std::size_t count);
	ThreadPlaces(const ThreadPlaces &) = delete;
	ThreadPlaces &operator=(const ThreadPlaces &) = delete;

	std::size_t count() const { return taken_.size(); }

	/// Whether a thread of `standing`, which holds no place, asks for one: it never asked, or a place has been given
	/// back since it was refused. No lock.
	bool may_ask(const Standing &standing) const {
		return !standing.refused || standing.given_back != given_back_.load(std::memory_order_relaxed);
	}

	/// Gives the calling thread a free place into `standing` (the main thread, `main`, place 0; any other thread one of
	/// the rest), under the lock; false, the refusal counted and kept in `standing`, when none is free.
	bool take(bool main, Standing &standing);
	/// Gives `standing`'s place back, as its thread ends; a thread refused before may then ask again.
	void give_back(Standing &standing);

	/// The times a thread asked for a place and found none free.
	std::uint32_t refusals() const { return refusals_.load(std::memory_order_relaxed); }

private:
	std::vector<bool> taken_;
	std::mutex mutex_;
	/// The places given back so far, compared by a refused thread with no lock.
	std::atomic<std::uint32_t> given_back_{ 0 };
	std::atomic<std::uint32_t> refusals_{ 0 };
};

} // namespace gubbins::capture
