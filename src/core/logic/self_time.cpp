#include "core/logic/self_time.h"

#include <algorithm>

namespace gubbins::logic {

std::int64_t SelfTime::second_of(std::int64_t usec) {
	const std::int64_t second = usec / USEC_PER_SECOND;
	return usec % USEC_PER_SECOND < 0 ? second - 1 : second;
}

bool SelfTime::live(const Bucket &bucket, std::int64_t now_second) {
	return bucket.second != EMPTY && bucket.second <= now_second &&
		   now_second - bucket.second < static_cast<std::int64_t>(SECONDS);
}

void SelfTime::add(std::int64_t now_usec, std::int64_t cost_usec) {
	const std::int64_t second = second_of(now_usec);
	const std::int64_t count = static_cast<std::int64_t>(SECONDS);
	Bucket &bucket = buckets_[static_cast<std::size_t>(((second % count) + count) % count)];
	if (bucket.second != second) {
		// The slot last held a second at least ten before this one (or none): it starts afresh.
		bucket = Bucket{ second, 0, 0, 0 };
	}
	const std::int64_t cost = std::max<std::int64_t>(cost_usec, 0);
	bucket.sum_usec += cost;
	++bucket.frames;
	bucket.worst_usec = std::max(bucket.worst_usec, cost);
}

double SelfTime::mean_usec(std::int64_t now_usec) const {
	const std::int64_t now_second = second_of(now_usec);
	std::int64_t sum = 0;
	std::int64_t count = 0;
	for (const Bucket &bucket : buckets_) {
		if (live(bucket, now_second)) {
			sum += bucket.sum_usec;
			count += bucket.frames;
		}
	}
	return count > 0 ? static_cast<double>(sum) / static_cast<double>(count) : 0.0;
}

std::int64_t SelfTime::worst_usec(std::int64_t now_usec) const {
	const std::int64_t now_second = second_of(now_usec);
	std::int64_t worst = 0;
	for (const Bucket &bucket : buckets_) {
		if (live(bucket, now_second)) {
			worst = std::max(worst, bucket.worst_usec);
		}
	}
	return worst;
}

SelfTime::Costs SelfTime::costs(std::int64_t now_usec) const {
	if (frames(now_usec) == 0) {
		return {};
	}
	return { mean_usec(now_usec), static_cast<double>(worst_usec(now_usec)) };
}

std::int64_t SelfTime::frames(std::int64_t now_usec) const {
	const std::int64_t now_second = second_of(now_usec);
	std::int64_t count = 0;
	for (const Bucket &bucket : buckets_) {
		if (live(bucket, now_second)) {
			count += bucket.frames;
		}
	}
	return count;
}

void SelfTime::clear() {
	buckets_.fill(Bucket{});
}

} // namespace gubbins::logic
