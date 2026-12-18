#include "modules/capture/logic/thread_places.h"

#include <algorithm>

namespace gubbins::capture {

ThreadPlaces::ThreadPlaces(std::size_t count) : taken_(std::max<std::size_t>(count, 1), false) {}

bool ThreadPlaces::take(bool main, Standing &standing) {
	const std::lock_guard<std::mutex> lock(mutex_);
	std::size_t place = NO_PLACE;
	if (main) {
		place = taken_[0] ? NO_PLACE : 0;
	} else {
		for (std::size_t index = 1; index < taken_.size(); ++index) {
			if (!taken_[index]) {
				place = index;
				break;
			}
		}
	}
	if (place == NO_PLACE) {
		standing.refused = true;
		standing.given_back = given_back_.load(std::memory_order_relaxed);
		refusals_.fetch_add(1, std::memory_order_relaxed);
		return false;
	}
	taken_[place] = true;
	standing.place = place;
	standing.refused = false;
	return true;
}

void ThreadPlaces::give_back(Standing &standing) {
	if (standing.place == NO_PLACE) {
		return;
	}
	const std::lock_guard<std::mutex> lock(mutex_);
	taken_[standing.place] = false;
	standing.place = NO_PLACE;
	given_back_.fetch_add(1, std::memory_order_relaxed);
}

} // namespace gubbins::capture
