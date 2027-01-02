#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "modules/remote/logic/watch_events.h"

namespace gubbins::remote {

/// The last rows of numbers of a watch. Its room is made once, so a row that is added allocates nothing.
class WatchRing {
public:
	/// What a record shows before its event began, and after.
	static constexpr std::int64_t BEFORE_USEC = 30'000'000;
	static constexpr std::int64_t AFTER_USEC = 5'000'000;
	/// Four rows a second for that time.
	static constexpr std::size_t ROWS = 140;

	/// What a ring and what a full record of `columns` numbers a row take.
	static constexpr std::size_t bytes_of(std::size_t columns) { return sizeof(WatchRecord) + ROWS * (columns * sizeof(float) + sizeof(std::int64_t)); }

	explicit WatchRing(std::size_t columns) : columns_(columns), values_(ROWS * columns), times_(ROWS) {}

	void add(std::int64_t now_usec, std::span<const double> row) {
		times_[next_] = now_usec;
		std::transform(row.begin(), row.end(), values_.begin() + static_cast<std::ptrdiff_t>(next_ * columns_), [](double value) { return static_cast<float>(value); });
		next_ = (next_ + 1) % ROWS;
		count_ = std::min(count_ + 1, ROWS);
	}

	/// The rows since `from_usec`.
	std::shared_ptr<const WatchRecord> record(std::int64_t from_usec) const {
		auto record = std::make_shared<WatchRecord>();
		record->times_usec.reserve(count_);
		record->values.reserve(count_ * columns_);
		for (std::size_t index = 0; index < count_; ++index) {
			const std::size_t row = (next_ + ROWS - count_ + index) % ROWS;
			if (times_[row] < from_usec) {
				continue;
			}
			record->times_usec.push_back(times_[row]);
			const auto first = values_.begin() + static_cast<std::ptrdiff_t>(row * columns_);
			record->values.insert(record->values.end(), first, first + static_cast<std::ptrdiff_t>(columns_));
		}
		return record;
	}

	/// Makes room for `columns` numbers a row, and keeps the rows, whose new numbers are not measured.
	void widen(std::size_t columns) {
		WatchRing wide(columns);
		std::vector<double> row(columns, std::numeric_limits<double>::quiet_NaN());
		for (std::size_t index = 0; index < count_; ++index) {
			const std::size_t from = (next_ + ROWS - count_ + index) % ROWS;
			std::copy_n(values_.begin() + static_cast<std::ptrdiff_t>(from * columns_), columns_, row.begin());
			wide.add(times_[from], row);
		}
		*this = std::move(wide);
	}

private:
	std::size_t columns_;
	std::vector<float> values_;
	std::vector<std::int64_t> times_;
	std::size_t next_ = 0;
	std::size_t count_ = 0;
};

} // namespace gubbins::remote
