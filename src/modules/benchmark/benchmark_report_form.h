#pragma once

#include <optional>
#include <string_view>

#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include "modules/benchmark/logic/judgement.h"

namespace gubbins {

class GubbinsHost;
class GubbinsRedactor;

} // namespace gubbins

/// The words and the form that a benchmark's runs, reports and comparisons share.
namespace gubbins::benchmark_form {

inline constexpr const char *RUN_FORMAT = "gubbins_benchmark_run";
inline constexpr const char *REPORT_FORMAT = "gubbins_benchmark";
inline constexpr const char *COMPARISON_FORMAT = "gubbins_benchmark_comparison";
/// The version of the three forms, moved whenever a field changes its meaning or goes. In version 1 the time of the scripts
/// was 0 in a run without a window, and a figure did not say whether higher is worse.
inline constexpr int VERSION = 2;

/// What the script that runs a benchmark exits with.
enum ExitCode {
	EXIT_PASS = 0,
	EXIT_FAIL = 1,
	EXIT_NO_RESULT = 2,
	EXIT_NOT_RUN = 3,
};

/// `verdict` as a report writes it: "pass", "fail" or "no_result".
const char *name_of(benchmark::Verdict verdict);
ExitCode exit_code_of(benchmark::Verdict verdict);
/// `verdict` as a comparison writes it: "lower", "higher", "no_change" or "no_result".
const char *name_of(benchmark::ChangeVerdict verdict);

/// The reason `code` in the player's language; the code itself for one it does not know.
godot::String reason_text(const GubbinsHost &host, const godot::String &code);

/// Writes `reason` and `reason_text` into `fields`, both null where `code` is empty.
void write_reason(godot::Dictionary &fields, const GubbinsHost &host, const godot::String &code);
/// Writes `estimate`, `low` and `high` into `fields`, each null without an interval.
void write_interval(godot::Dictionary &fields, const std::optional<benchmark::Interval> &interval);

/// `value` of a figure in `unit` ("ms", "bytes", "percent", "count" or "number"), as a table shows it.
godot::String value_in(const godot::String &unit, double value);
/// The number `key` of `fields` as `value_in` shows it, or a dash where it has none.
godot::String cell(const godot::Dictionary &fields, const char *key, const godot::String &unit);
/// `text` as a cell of a Markdown table: on one line, and with no bar that would end the cell.
godot::String table_text(const godot::String &text);

/// `message` of a run as a report's list shows it: its kind, its text on one line and its place.
godot::String message_text(const godot::Dictionary &message);

/// `value`, as JSON gives it, with each text in it redacted as an evidence bundle is, and each value whose key names a
/// secret taken out. The keys stay: two reports are compared by them, and the redactor's words depend on the machine.
godot::Variant redacted(const godot::Variant &value, GubbinsRedactor &redactor, const godot::String &key = {});

/// Writes `text` to `path`, whose folder is made. An error, printed, where it cannot.
godot::Error write_text(const godot::String &path, const godot::String &text);

} // namespace gubbins::benchmark_form
