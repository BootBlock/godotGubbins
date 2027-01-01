#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gubbins::trigger {

/// One step of a compiled expression, run on a stack of numbers.
enum class OpCode : std::uint8_t {
	CONSTANT, ///< Pushes `constants[operand]`.
	METRIC, ///< Pushes the metric in slot `operand`.
	NEGATE,
	ADD,
	SUBTRACT,
	MULTIPLY,
	DIVIDE,
	LESS,
	LESS_EQUAL,
	GREATER,
	GREATER_EQUAL,
	EQUAL,
	NOT_EQUAL,
	AND,
	OR,
	NOT,
	MIN,
	MAX,
	/// Pops a value, adds it to slope window `operand` and pushes the window's slope a second.
	SLOPE,
	/// Pops a value and pushes whether it differs from the last known one, which change memory `operand` keeps.
	CHANGED,
};

struct Op {
	OpCode code = OpCode::CONSTANT;
	std::uint32_t operand = 0;
};

/// An expression of the trigger language compiled once, at load, into a flat postfix program over metric slots, so
/// evaluating it is a walk of `ops` on a stack of `stack_depth` numbers, with no parsing, no lookup by name and no
/// allocation.
struct Program {
	std::vector<Op> ops;
	std::vector<double> constants;
	/// The span of each `slope` call's window, in microseconds, in the order of their `SLOPE` operands.
	std::vector<std::int64_t> slope_windows_usec;
	/// How many `changed` calls it has, each with a memory of its own.
	std::size_t changes = 0;
	/// The most numbers the stack holds at once.
	std::size_t stack_depth = 0;
	/// How long the expression must hold before it counts (its `for` clause), in microseconds; 0 for none.
	std::int64_t sustain_usec = 0;
};

/// Why an expression did not compile: the column of the fault (from 1) and what is wrong there.
struct CompileError {
	std::size_t column = 1;
	std::string reason;
};

/// What the compiler asks of the metrics: the slot of the metric `id` names, or nothing when no metric has that id.
/// A slot is an index into the values an evaluation is given. Asked once a metric a compile, never at run time.
class MetricResolver {
public:
	virtual ~MetricResolver() = default;
	virtual std::optional<std::uint32_t> resolve(std::string_view id) = 0;
};

} // namespace gubbins::trigger
