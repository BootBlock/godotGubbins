#include "modules/remote/log_keeper.h"

#include <string>
#include <utility>

#include "core/text.h"

namespace gubbins::remote {

namespace {

LogKind kind_of(godot::Logger::ErrorType type) {
	switch (type) {
		case godot::Logger::ERROR_TYPE_WARNING:
			return LogKind::WARNING;
		case godot::Logger::ERROR_TYPE_SCRIPT:
			return LogKind::SCRIPT_ERROR;
		case godot::Logger::ERROR_TYPE_SHADER:
			return LogKind::SHADER_ERROR;
		default:
			return LogKind::ENGINE_ERROR;
	}
}

/// The frames of each language's scripts, a line each, the innermost first.
std::string stack_of(const godot::TypedArray<godot::Ref<godot::ScriptBacktrace>> &traces) {
	std::string stack;
	for (int64_t index = 0; index < traces.size(); ++index) {
		const godot::Ref<godot::ScriptBacktrace> trace = traces[index];
		if (trace.is_null()) {
			continue;
		}
		for (int32_t frame = 0; frame < trace->get_frame_count(); ++frame) {
			stack += (stack.empty() ? "    " : "\n    ") + utf8_of(trace->get_frame_function(frame)) + " (" +
					utf8_of(trace->get_frame_file(frame)) + ":" + std::to_string(trace->get_frame_line(frame)) + ")";
		}
	}
	return stack;
}

} // namespace

LogKeeper &LogKeeper::shared() {
	static LogKeeper keeper;
	return keeper;
}

void LogKeeper::start(LogRing::Clean clean) {
	ring_.clean_before_cut(std::move(clean));
	main_thread_ = std::this_thread::get_id();
	LogListener::add(*this);
}

void LogKeeper::stop() {
	LogListener::remove(*this);
}

void LogKeeper::on_message(const godot::String &message, bool error) {
	LogEntry entry;
	entry.kind = error ? LogKind::ENGINE_ERROR : LogKind::OUTPUT;
	entry.on_main_thread = is_main_thread();
	entry.text = utf8_of(message);
	while (!entry.text.empty() && (entry.text.back() == '\n' || entry.text.back() == '\r')) {
		entry.text.pop_back();
	}
	ring_.add(std::move(entry));
}

void LogKeeper::on_error(const LogError &error) {
	LogEntry entry;
	entry.kind = kind_of(error.type);
	entry.on_main_thread = is_main_thread();
	entry.text = utf8_of(error.rationale.is_empty() ? error.code : error.rationale);
	entry.stack = stack_of(error.traces);
	// The place in the engine, or in a script that does not compile and so has no stack.
	const std::string place =
			utf8_of(error.function) + " (" + utf8_of(error.file) + ":" + std::to_string(error.line) + ")";
	if (entry.stack.empty() || entry.kind != LogKind::SCRIPT_ERROR) {
		entry.text += "\n    at: " + place;
	}
	ring_.add(std::move(entry));
}

} // namespace gubbins::remote
