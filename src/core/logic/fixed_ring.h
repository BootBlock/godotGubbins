#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace gubbins::logic {

/// A fixed run of the newest samples: a ring over storage sized once, so a sample pushed in steady state allocates
/// nothing and the oldest gives way to the newest. A sample of NaN is a gap (time a consumer took no samples), which a
/// graph draws as a break; `peak` passes over gaps.
class FixedRing {
public:
	/// A ring that keeps the newest `capacity` samples (at least one).
	explicit FixedRing(std::size_t capacity) : values_(std::max<std::size_t>(capacity, 1), 0.0f) {}

	std::size_t capacity() const { return values_.size(); }
	std::size_t count() const { return count_; }
	bool empty() const { return count_ == 0; }

	/// Adds `value` as the newest sample and returns the sample it replaced, or NaN while the ring was not full.
	float push(float value) {
		const float replaced = count_ == values_.size() ? values_[write_] : std::numeric_limits<float>::quiet_NaN();
		values_[write_] = value;
		write_ = (write_ + 1) % values_.size();
		count_ = std::min(count_ + 1, values_.size());
		return replaced;
	}

	/// Whether the next push replaces the oldest sample.
	bool full() const { return count_ == values_.size(); }

	/// Adds a gap, unless the newest sample is one already or there are none.
	void push_gap() {
		if (count_ > 0 && !std::isnan(newest())) {
			push(std::numeric_limits<float>::quiet_NaN());
		}
	}

	/// The sample `index` places from the oldest held (0 is the oldest, `count() - 1` the newest).
	float at(std::size_t index) const {
		const std::size_t size = values_.size();
		return values_[(write_ + size - count_ + index) % size];
	}

	/// The newest sample, or NaN with none.
	float newest() const { return count_ > 0 ? at(count_ - 1) : std::numeric_limits<float>::quiet_NaN(); }

	/// The largest sample held, gaps passed over, or 0 with none.
	float peak() const {
		float most = 0.0f;
		for (std::size_t index = 0; index < count_; ++index) {
			const float value = at(index);
			if (value > most) {
				most = value;
			}
		}
		return most;
	}

	/// Copies the held samples, oldest first, into `out` (which holds at least `count()` values).
	void copy_to(float *out) const {
		for (std::size_t index = 0; index < count_; ++index) {
			out[index] = at(index);
		}
	}

	/// Forgets every sample; the storage keeps its size.
	void clear() {
		write_ = 0;
		count_ = 0;
	}

private:
	std::vector<float> values_;
	std::size_t write_ = 0;
	std::size_t count_ = 0;
};

} // namespace gubbins::logic
