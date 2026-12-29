#include "modules/benchmark/benchmark_report_form.h"

#include <array>
#include <cmath>
#include <utility>

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/core/error_macros.hpp>

#include "core/gubbins_host.h"
#include "core/gubbins_redactor.h"
#include "core/logic/secrets.h"
#include "core/text.h"
#include "core/variant_number.h"

namespace gubbins::benchmark_form {

namespace {

constexpr std::array<std::pair<std::string_view, const char *>, 20> REASONS{ {
		{ benchmark::REASON_NOT_MEASURED, "No run measured it. Check its name, and that its code still runs." },
		{ benchmark::REASON_FRAMES_MISSING, "A run ended before it had every frame." },
		{ benchmark::REASON_HEADSET_UNUSED, "Nobody used the headset while the run waited." },
		{ benchmark::REASON_SAMPLES_UNKNOWN, "Its value was not known in some frames." },
		{ benchmark::REASON_TOO_FEW_RUNS, "Too few runs. Run the benchmark with more." },
		{ benchmark::REASON_SPANS_LIMIT, "The runs lie on both sides of the limit. Do more runs, or make them steadier." },
		{ benchmark::REASON_WORK_FAILED, "An error stopped a part of the work. The report names it." },
		{ benchmark::REASON_PACED,
				"Something held the frames back, so this is not the time of the game. Judge `work`, or `process` where `work` was held too." },
		{ "module_off", "The module that measures it is off." },
		{ "unknown_figure", "No figure has this name." },
		{ "spans_dropped", "Scopes ran too often in one frame, and some were not recorded." },
		{ "warm_up_too_short", "The warm-up is too short to judge hitches. Use 120 frames or more." },
		{ "no_rendering_device",
				"This renderer gives no GPU timestamps. Use the Forward+ or the Mobile renderer in a window." },
		{ "no_frames", "The run ended before it measured a frame." },
		{ "no_renderer_marks", "The renderer did not mark its own passes. Turn on the benchmark's renderer_passes." },
		{ "timestamps_lost", "The game reads data back from the GPU in every frame, which drops the timestamps." },
		{ "runs_differ", "The runs of this condition had different settings or machines." },
		{ "rounds_differ", "The two conditions did not run in the same rounds." },
		{ "no_condition", "The report has no run of this condition." },
		{ "conditions_differ", "The baseline was taken under other conditions." },
} };

} // namespace

const char *name_of(benchmark::Verdict verdict) {
	switch (verdict) {
		case benchmark::Verdict::PASS:
			return "pass";
		case benchmark::Verdict::FAIL:
			return "fail";
		case benchmark::Verdict::NO_RESULT:
			break;
	}
	return "no_result";
}

ExitCode exit_code_of(benchmark::Verdict verdict) {
	switch (verdict) {
		case benchmark::Verdict::PASS:
			return EXIT_PASS;
		case benchmark::Verdict::FAIL:
			return EXIT_FAIL;
		case benchmark::Verdict::NO_RESULT:
			break;
	}
	return EXIT_NO_RESULT;
}

const char *name_of(benchmark::ChangeVerdict verdict) {
	switch (verdict) {
		case benchmark::ChangeVerdict::LOWER:
			return "lower";
		case benchmark::ChangeVerdict::HIGHER:
			return "higher";
		case benchmark::ChangeVerdict::NO_CHANGE:
			return "no_change";
		case benchmark::ChangeVerdict::NO_RESULT:
			break;
	}
	return "no_result";
}

godot::String reason_text(const GubbinsHost &host, const godot::String &code) {
	const std::string key = utf8_of(code);
	for (const auto &[known, text] : REASONS) {
		if (key == known) {
			return host.translate(text);
		}
	}
	return code;
}

void write_reason(godot::Dictionary &fields, const GubbinsHost &host, const godot::String &code) {
	fields["reason"] = code.is_empty() ? godot::Variant() : godot::Variant(code);
	fields["reason_text"] = code.is_empty() ? godot::Variant() : godot::Variant(reason_text(host, code));
}

void write_interval(godot::Dictionary &fields, const std::optional<benchmark::Interval> &interval) {
	fields["estimate"] = interval.has_value() ? godot::Variant(interval->estimate) : godot::Variant();
	fields["low"] = interval.has_value() ? godot::Variant(interval->low) : godot::Variant();
	fields["high"] = interval.has_value() ? godot::Variant(interval->high) : godot::Variant();
}

godot::String value_in(const godot::String &unit, double value) {
	if (unit == "ms") {
		return value_text(value, logic::ValueUnit::MILLISECONDS, 3);
	}
	if (unit == "bytes") {
		return value_text(value, logic::ValueUnit::BYTES, 2);
	}
	if (unit == "percent") {
		return value_text(value, logic::ValueUnit::PERCENT, 1);
	}
	// A count that is a mean, or half of one between two runs, is not whole.
	const bool whole = value == std::round(value);
	return value_text(value, whole ? logic::ValueUnit::COUNT : logic::ValueUnit::NONE, whole ? 0 : 2);
}

godot::String cell(const godot::Dictionary &fields, const char *key, const godot::String &unit) {
	const double value = number_or_nan(fields.get(key, godot::Variant()));
	return std::isnan(value) ? godot::String("-") : value_in(unit, value);
}

godot::String table_text(const godot::String &text) {
	return text.replace("|", "\\|").replace("\r", " ").replace("\n", " ");
}

godot::String message_place(const godot::Dictionary &message) {
	return godot::vformat("%s:%d %s", message["file"], static_cast<int64_t>(message["line"]), message["function"]);
}

godot::String message_text(const godot::Dictionary &message) {
	return godot::String(message["kind"]) + ": " + table_text(message["text"]) + " `" + table_text(message_place(message)) + "`";
}

godot::Variant redacted(const godot::Variant &value, GubbinsRedactor &redactor, const godot::String &key) {
	const godot::Variant::Type type = value.get_type();
	if (type == godot::Variant::NIL || type == godot::Variant::BOOL) {
		return value;
	}
	if (logic::is_secret_name(utf8_of(key))) {
		return "<token>";
	}
	if (type == godot::Variant::DICTIONARY) {
		const godot::Dictionary fields = value;
		const godot::Array keys = fields.keys();
		godot::Dictionary out;
		for (int64_t index = 0; index < keys.size(); ++index) {
			out[keys[index]] = redacted(fields[keys[index]], redactor, godot::String(keys[index]));
		}
		return out;
	}
	if (type == godot::Variant::ARRAY) {
		const godot::Array items = value;
		godot::Array out;
		for (int64_t index = 0; index < items.size(); ++index) {
			out.push_back(redacted(items[index], redactor, key));
		}
		return out;
	}
	return type == godot::Variant::STRING ? godot::Variant(redactor.redact(value)) : value;
}

godot::Error write_text(const godot::String &path, const godot::String &text) {
	const godot::Error made = godot::DirAccess::make_dir_recursive_absolute(path.get_base_dir());
	ERR_FAIL_COND_V_MSG(made != godot::OK, made, "GubbinsBenchmark: the folder of " + path + " could not be made.");
	const godot::Ref<godot::FileAccess> file = godot::FileAccess::open(path, godot::FileAccess::WRITE);
	ERR_FAIL_COND_V_MSG(file.is_null(), godot::FileAccess::get_open_error(),
			"GubbinsBenchmark: " + path + " could not be written.");
	const bool stored = file->store_string(text);
	file->close();
	ERR_FAIL_COND_V_MSG(!stored, godot::ERR_FILE_CANT_WRITE, "GubbinsBenchmark: " + path + " could not be written.");
	return godot::OK;
}

} // namespace gubbins::benchmark_form
