#include "core/logic/trigger_evaluator.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace gubbins::trigger {

namespace {

constexpr double UNKNOWN = std::numeric_limits<double>::quiet_NaN();
constexpr double TRUE_VALUE = 1.0;
constexpr double FALSE_VALUE = 0.0;

bool known(double value) {
	return value == value;
}

/// A comparison's answer: unknown when either side is.
double compared(double left, double right, bool answer) {
	return known(left) && known(right) ? (answer ? TRUE_VALUE : FALSE_VALUE) : UNKNOWN;
}

double both(double left, double right) {
	if ((known(left) && left == 0.0) || (known(right) && right == 0.0)) {
		return FALSE_VALUE;
	}
	return known(left) && known(right) ? TRUE_VALUE : UNKNOWN;
}

double either(double left, double right) {
	if (holds(left) || holds(right)) {
		return TRUE_VALUE;
	}
	return known(left) && known(right) ? FALSE_VALUE : UNKNOWN;
}

/// `min` and `max` of an unknown side are unknown (std::fmin would pass over it).
double lesser(double left, double right) {
	return known(left) && known(right) ? std::min(left, right) : UNKNOWN;
}

double greater(double left, double right) {
	return known(left) && known(right) ? std::max(left, right) : UNKNOWN;
}

} // namespace

ProgramState::ProgramState(const Program &program, std::int64_t interval_usec) {
	stack_.resize(program.stack_depth);
	seen_.assign(program.changes, UNKNOWN);
	slopes_.resize(program.slope_windows_usec.size());
	const std::int64_t interval = std::max<std::int64_t>(interval_usec, 1);
	for (std::size_t index = 0; index < slopes_.size(); ++index) {
		const std::int64_t window = program.slope_windows_usec[index];
		// The values of the window and the one before it, so the oldest is a whole window older than the newest.
		const auto size = static_cast<std::size_t>(std::max<std::int64_t>((window + interval / 2) / interval, 1) + 1);
		slopes_[index].times_usec.resize(size);
		slopes_[index].values.resize(size);
	}
}

void ProgramState::clear() {
	for (SlopeWindow &slope : slopes_) {
		slope.next = 0;
		slope.count = 0;
	}
	std::fill(seen_.begin(), seen_.end(), UNKNOWN);
}

double ProgramState::SlopeWindow::add(std::int64_t now_usec, double value) {
	const std::size_t size = values.size();
	times_usec[next] = now_usec;
	values[next] = value;
	next = (next + 1) % size;
	count = std::min(count + 1, size);
	if (count < size) {
		return UNKNOWN;
	}
	// A least-squares fit over times taken from the newest, in seconds, so large clock readings lose no precision.
	double time_sum = 0.0;
	double value_sum = 0.0;
	for (std::size_t index = 0; index < size; ++index) {
		if (!known(values[index])) {
			return UNKNOWN;
		}
		time_sum += static_cast<double>(times_usec[index] - now_usec) / 1'000'000.0;
		value_sum += values[index];
	}
	const double count_d = static_cast<double>(size);
	const double time_mean = time_sum / count_d;
	const double value_mean = value_sum / count_d;
	double covariance = 0.0;
	double variance = 0.0;
	for (std::size_t index = 0; index < size; ++index) {
		const double time = static_cast<double>(times_usec[index] - now_usec) / 1'000'000.0 - time_mean;
		covariance += time * (values[index] - value_mean);
		variance += time * time;
	}
	return variance > 0.0 ? covariance / variance : UNKNOWN;
}

double evaluate(const Program &program, ProgramState &state, std::span<const double> metrics, std::int64_t now_usec) {
	double *stack = state.stack_.data();
	std::size_t top = 0;
	for (const Op &op : program.ops) {
		switch (op.code) {
			case OpCode::CONSTANT:
				stack[top++] = program.constants[op.operand];
				continue;
			case OpCode::METRIC:
				stack[top++] = op.operand < metrics.size() ? metrics[op.operand] : UNKNOWN;
				continue;
			case OpCode::NEGATE:
				stack[top - 1] = -stack[top - 1];
				continue;
			case OpCode::NOT: {
				const double value = stack[top - 1];
				stack[top - 1] = known(value) ? (value == 0.0 ? TRUE_VALUE : FALSE_VALUE) : UNKNOWN;
				continue;
			}
			case OpCode::SLOPE:
				stack[top - 1] = state.slopes_[op.operand].add(now_usec, stack[top - 1]);
				continue;
			case OpCode::CHANGED: {
				const double value = stack[top - 1];
				double &seen = state.seen_[op.operand];
				stack[top - 1] = compared(seen, value, seen != value);
				seen = known(value) ? value : seen;
				continue;
			}
			default:
				break;
		}
		// A binary op: the right side on top.
		const double right = stack[--top];
		const double left = stack[top - 1];
		double &result = stack[top - 1];
		switch (op.code) {
			case OpCode::ADD:
				result = left + right;
				break;
			case OpCode::SUBTRACT:
				result = left - right;
				break;
			case OpCode::MULTIPLY:
				result = left * right;
				break;
			case OpCode::DIVIDE:
				result = left / right;
				break;
			case OpCode::LESS:
				result = compared(left, right, left < right);
				break;
			case OpCode::LESS_EQUAL:
				result = compared(left, right, left <= right);
				break;
			case OpCode::GREATER:
				result = compared(left, right, left > right);
				break;
			case OpCode::GREATER_EQUAL:
				result = compared(left, right, left >= right);
				break;
			case OpCode::EQUAL:
				result = compared(left, right, left == right);
				break;
			case OpCode::NOT_EQUAL:
				result = compared(left, right, left != right);
				break;
			case OpCode::AND:
				result = both(left, right);
				break;
			case OpCode::OR:
				result = either(left, right);
				break;
			case OpCode::MIN:
				result = lesser(left, right);
				break;
			case OpCode::MAX:
				result = greater(left, right);
				break;
			default:
				break;
		}
	}
	return top > 0 ? stack[top - 1] : UNKNOWN;
}

} // namespace gubbins::trigger
