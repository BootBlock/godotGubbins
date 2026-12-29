#include "modules/benchmark/run_log.h"

#include <string>

#include <godot_cpp/classes/engine.hpp>

#include "core/text.h"

namespace gubbins {

namespace {

/// Where `error` came from: the innermost script that ran, else what the engine names.
std::string place_of(const LogError &error) {
	for (int64_t index = 0; index < error.traces.size(); ++index) {
		const godot::Ref<godot::ScriptBacktrace> trace = error.traces[index];
		if (trace.is_valid() && trace->get_frame_count() > 0) {
			return utf8_of(trace->get_frame_file(0)) + ":" + std::to_string(trace->get_frame_line(0)) + " " +
					utf8_of(trace->get_frame_function(0));
		}
	}
	return utf8_of(error.file) + ":" + std::to_string(error.line) + " " + utf8_of(error.function);
}

} // namespace

std::int64_t RunLog::holders_ = 0;

RunLog &RunLog::shared() {
	static RunLog log;
	return log;
}

void RunLog::acquire() {
	if (holders_++ == 0) {
		shared().messages_.clear();
		LogListener::add(shared());
	}
}

void RunLog::release() {
	if (holders_ > 0 && --holders_ == 0) {
		LogListener::remove(shared());
	}
}

void RunLog::on_error(const LogError &error) {
	messages_.add(log_kind_of(error.type), utf8_of(error.rationale.is_empty() ? error.code : error.rationale), place_of(error),
			godot::Engine::get_singleton()->get_process_frames());
}

} // namespace gubbins
