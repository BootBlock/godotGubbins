#pragma once

#include <string_view>

#include "core/logic/trigger_program.h"

namespace gubbins::trigger {

/// Where an expression is used, which decides whether it may read time: end in a `for` clause, or take a `slope`.
enum class ExpressionKind : std::uint8_t {
	TRIGGER, ///< A rule's trigger: `expr ['for' duration]`.
	VALUE, ///< A rule's cost: an expression alone, evaluated once a diagnose window as a trigger is.
	SNAPSHOT, ///< A judgement of one reading, evaluated once: no `for` clause and no `slope`, which need time to pass.
};

/// Compiles `text`, an expression of the trigger language, into `program` over the slots `metrics` gives each metric
/// id. Returns false and fills `error` (the column of the fault and the reason) when it does not compile; `program` is
/// then unspecified.
///
/// The language, loosest binding first: `or`; `and`; `not`; one comparison (`<`, `<=`, `>`, `>=`, `==`, `!=`, which
/// do not chain); `+` and `-`; `*` and `/`; unary `-`; then a number, a metric id, a function call or a parenthesised
/// expression. Binary operators associate to the left. A number may carry a unit straight after it: `ms` and `s` (a
/// time, in milliseconds: `2s` is 2000) or `KiB`, `MiB` and `GiB` (bytes). `KB`, `MB` and `GB` are refused as
/// ambiguous between 1000 and 1024. A metric id is letters, digits, `_`, `.` and `/`, starting with a letter or `_`; any
/// other is written in quotes, `'gpu_renderer_pass.Render Shadows.p95'` or with `"`, and holds any character but its
/// own quote.
/// The functions are `slope(expr, duration)` (the change of `expr` a second over the last `duration`, a least-squares
/// fit of its values at each evaluation), `min(a, b)`, `max(a, b)` and `changed(expr)` (true in the evaluation that
/// finds another value than the last known one, never in the first). A trigger may end in `for <duration>`: it then
/// counts only once it has held that long. A duration is a number with `ms` or `s`. A snapshot has neither the `for`
/// clause nor `slope` nor `changed`.
bool compile(std::string_view text, ExpressionKind kind, MetricResolver &metrics, Program &program, CompileError &error);

} // namespace gubbins::trigger
