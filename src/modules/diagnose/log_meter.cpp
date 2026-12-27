#include "modules/diagnose/log_meter.h"

#include <string>

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/script_backtrace.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/text.h"

namespace gubbins {

namespace {

/// Whether this thread is reading a place: what that prints is not the game's.
thread_local bool reading_place = false;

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

godot::Ref<LogMeter> LogMeter::shared_;
std::int64_t LogMeter::holders_ = 0;

void LogMeter::acquire() {
	if (shared_.is_null()) {
		shared_.instantiate();
		godot::OS::get_singleton()->add_logger(shared_);
	}
	if (holders_++ == 0) {
		shared_->tally_.clear();
		shared_->held_.store(true, std::memory_order_release);
	}
}

void LogMeter::release() {
	if (holders_ > 0 && --holders_ == 0) {
		shared_->held_.store(false, std::memory_order_release);
	}
}

const diagnose::LogTally *LogMeter::tally() {
	return holders_ > 0 ? &shared_->tally_ : nullptr;
}

void LogMeter::shut_down() {
	if (shared_.is_valid()) {
		shared_->held_.store(false, std::memory_order_release);
		godot::OS::get_singleton()->remove_logger(shared_);
		shared_.unref();
	}
	holders_ = 0;
}

void LogMeter::_log_message(const godot::String & /*message*/, bool error) {
	if (!held_.load(std::memory_order_acquire) || error || reading_place) {
		return;
	}
	const std::uint64_t chosen =
			tally_.add(static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec()));
	if (chosen == diagnose::LogTally::NOT_CHOSEN) {
		return;
	}
	reading_place = true;
	const std::string where = running_place();
	reading_place = false;
	tally_.place(chosen, where);
}

} // namespace gubbins
