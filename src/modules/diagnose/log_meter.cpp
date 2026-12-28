#include "modules/diagnose/log_meter.h"

#include <string>

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/script_backtrace.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/text.h"

namespace gubbins {

namespace {

/// The innermost place of the scripts that run on this thread ("res://enemy.gd:41"), or empty where none does.
std::string running_place() {
	const godot::TypedArray<godot::ScriptBacktrace> traces =
			godot::Engine::get_singleton()->capture_script_backtraces(false);
	for (int64_t index = 0; index < traces.size(); ++index) {
		const godot::Ref<godot::ScriptBacktrace> trace = traces[index];
		if (trace.is_valid() && trace->get_frame_count() > 0) {
			return utf8_of(trace->get_frame_file(0) + godot::String(":") + godot::String::num_int64(trace->get_frame_line(0)));
		}
	}
	return {};
}

} // namespace

std::int64_t LogMeter::holders_ = 0;

LogMeter &LogMeter::shared() {
	static LogMeter meter;
	return meter;
}

void LogMeter::acquire() {
	if (holders_++ == 0) {
		shared().tally_.clear();
		LogListener::add(shared());
	}
}

void LogMeter::release() {
	if (holders_ > 0 && --holders_ == 0) {
		LogListener::remove(shared());
	}
}

const diagnose::LogTally *LogMeter::tally() {
	return holders_ > 0 ? &shared().tally_ : nullptr;
}

void LogMeter::on_message(const godot::String & /*message*/, bool error) {
	if (error) {
		return;
	}
	const std::uint64_t chosen =
			tally_.add(static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec()));
	if (chosen != diagnose::LogTally::NOT_CHOSEN) {
		tally_.place(chosen, running_place());
	}
}

} // namespace gubbins
