#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "modules/remote/logic/value_record.h"

namespace gubbins::remote {

/// The numbers of a finished record, apart from the game that made it.
struct RecordedRun {
	struct Value {
		std::string path;
		std::string property;
		ValueKind kind = ValueKind::NONE;
	};

	std::int64_t ticks_per_second = 0;
	/// The physics frame of step 1.
	std::int64_t first_frame = 0;
	std::int64_t steps = 0;
	/// The first step whose numbers are left.
	std::int64_t first = 1;
	std::vector<Value> values;
	std::vector<ValueRecord::Input> inputs;
	/// For each step from `first` on, each value.
	std::vector<Reading> readings;

	const Reading &reading(std::int64_t step, std::size_t value) const {
		return readings[static_cast<std::size_t>(step - first) * values.size() + value];
	}
};

/// A finished record as bytes, for a program on the same machine. The largest record fits in one message.
std::string packed_run(const ValueRecord &record, std::int64_t ticks_per_second);
/// Nothing for bytes that are no such run.
std::optional<RecordedRun> unpacked_run(std::string_view bytes);

/// A number that stands for an input: the same in each run and on each system.
std::uint64_t input_number(std::string_view text);

} // namespace gubbins::remote
