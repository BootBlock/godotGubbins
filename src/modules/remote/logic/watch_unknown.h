#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "core/logic/trigger_program.h"
#include "modules/remote/logic/budget_row.h"

namespace gubbins::remote {

/// For how long nobody knew whether the condition of a watch was true.
struct WatchUnknown {
	std::int64_t looked_usec = 0;
	/// The condition had no answer, because a value was missing.
	std::int64_t missing_usec = 0;
	/// It had all values and no answer, as `slope` before its time is full.
	std::int64_t early_usec = 0;
	/// The value that was missing last, and why.
	std::size_t column = 0;
	NotJudged why = NotJudged::NO_VALUE;
	bool has_slope = false;

	std::int64_t usec() const { return missing_usec + early_usec; }

	/// Whether `program` had an answer for `row`, which stands for `since_usec`. Gives the column of a value that was missing.
	std::optional<std::size_t> note(const trigger::Program &program, std::span<const double> row, bool is_known, std::int64_t since_usec) {
		looked_usec += since_usec;
		if (is_known) {
			return std::nullopt;
		}
		for (const trigger::Op &op : program.ops) {
			if (op.code == trigger::OpCode::METRIC && std::isnan(row[op.operand])) {
				missing_usec += since_usec;
				column = op.operand;
				return column;
			}
		}
		early_usec += since_usec;
		has_slope = !program.slope_windows_usec.empty();
		return std::nullopt;
	}
};

} // namespace gubbins::remote
