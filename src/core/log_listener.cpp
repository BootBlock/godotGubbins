#include "core/log_listener.h"

#include <algorithm>

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/core/error_macros.hpp>

namespace gubbins {

namespace {

/// Whether this thread is in a reader: what that prints is not the game's.
thread_local bool is_in_reader = false;

} // namespace

logic::LogKind log_kind_of(godot::Logger::ErrorType type) {
	switch (type) {
		case godot::Logger::ERROR_TYPE_WARNING:
			return logic::LogKind::WARNING;
		case godot::Logger::ERROR_TYPE_SCRIPT:
			return logic::LogKind::SCRIPT_ERROR;
		case godot::Logger::ERROR_TYPE_SHADER:
			return logic::LogKind::SHADER_ERROR;
		default:
			return logic::LogKind::ENGINE_ERROR;
	}
}

godot::Ref<godot::ScriptBacktrace> running_trace(const godot::TypedArray<godot::Ref<godot::ScriptBacktrace>> &traces) {
	for (std::int64_t index = 0; index < traces.size(); ++index) {
		if (const godot::Ref<godot::ScriptBacktrace> trace = traces[index]; trace.is_valid() && trace->get_frame_count() > 0) {
			return trace;
		}
	}
	return {};
}

godot::Ref<LogListener> LogListener::shared_;

void LogListener::add(LogReader &reader) {
	if (shared_.is_null()) {
		shared_.instantiate();
		godot::OS::get_singleton()->add_logger(shared_);
	}
	auto &readers = shared_->readers_;
	const auto is_free = [](const std::atomic<LogReader *> &place) { return place.load(std::memory_order_relaxed) == nullptr; };
	const auto free = std::find_if(readers.begin(), readers.end(), is_free);
	ERR_FAIL_COND_MSG(free == readers.end(), "The log listener has no place for one more reader.");
	free->store(&reader, std::memory_order_release);
}

void LogListener::remove(LogReader &reader) {
	if (shared_.is_null()) {
		return;
	}
	for (std::atomic<LogReader *> &place : shared_->readers_) {
		if (place.load(std::memory_order_relaxed) == &reader) {
			place.store(nullptr, std::memory_order_release);
		}
	}
}

void LogListener::shut_down() {
	if (shared_.is_valid()) {
		for (std::atomic<LogReader *> &place : shared_->readers_) {
			place.store(nullptr, std::memory_order_release);
		}
		godot::OS::get_singleton()->remove_logger(shared_);
		shared_.unref();
	}
}

template <typename Tell>
void LogListener::tell_each(const Tell &tell) {
	for (const std::atomic<LogReader *> &place : readers_) {
		LogReader *reader = place.load(std::memory_order_acquire);
		if (reader != nullptr && !is_in_reader) {
			is_in_reader = true;
			tell(*reader);
			is_in_reader = false;
		}
	}
}

void LogListener::_log_message(const godot::String &message, bool error) {
	tell_each([&](LogReader &reader) { reader.on_message(message, error); });
}

void LogListener::_log_error(const godot::String &function, const godot::String &file, std::int32_t line,
		const godot::String &code, const godot::String &rationale, bool /*editor_notify*/, std::int32_t error_type,
		const godot::TypedArray<godot::Ref<godot::ScriptBacktrace>> &script_backtraces) {
	const LogError error{ function, file, line, code, rationale, static_cast<godot::Logger::ErrorType>(error_type),
		script_backtraces };
	tell_each([&](LogReader &reader) { reader.on_error(error); });
}

} // namespace gubbins
