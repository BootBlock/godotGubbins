#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/logic/trigger_program.h"

namespace gubbins::trigger {

/// What one compiled program keeps between its evaluations: its stack and each `slope` call's window of past values,
/// all sized once, from the program and the interval it is evaluated at, so an evaluation allocates nothing.
class ProgramState {
public:
	ProgramState() = default;
	/// The state of `program`, evaluated once each `interval_usec`: each slope keeps the values of its window and one
	/// more, so the oldest it fits is a whole window older than the newest.
	ProgramState(const Program &program, std::int64_t interval_usec);

	/// Forgets every slope's past values, and what each `changed` saw.
	void clear();

	/// A slope's window of past values: a ring of evaluation times and values.
	struct SlopeWindow {
		std::vector<std::int64_t> times_usec;
		std::vector<double> values;
		std::size_t next = 0;
		std::size_t count = 0;

		/// Adds `value` at `now_usec` and answers the least-squares change of the values a second, or NAN until the
		/// window is full or while a value in it is not measured.
		double add(std::int64_t now_usec, double value);
	};

private:
	friend double evaluate(const Program &program, ProgramState &state, std::span<const double> metrics,
			std::int64_t now_usec);

	std::vector<double> stack_;
	std::vector<SlopeWindow> slopes_;
	/// The last known value of each `changed` call, or NAN.
	std::vector<double> seen_;
};

/// Runs `program` over `metrics` (one value a slot, NAN for one not measured) at `now_usec` and answers its value.
///
/// NAN is "unknown": arithmetic on it gives NAN; a comparison with it is unknown, never true; `not` unknown is
/// unknown; `a and b` is false when either is false, else unknown when either is, else true; `a or b` is true when
/// either is true, else unknown when either is, else false. True is 1 and false 0; a number is true unless it is 0.
/// So an unmeasured figure never makes an expression true (`holds`), however it is negated.
double evaluate(const Program &program, ProgramState &state, std::span<const double> metrics, std::int64_t now_usec);

/// Whether `value`, an evaluation's answer, is true: known and not 0.
inline bool holds(double value) {
	return value == value && value != 0.0;
}

} // namespace gubbins::trigger
