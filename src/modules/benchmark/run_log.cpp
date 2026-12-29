#include "modules/benchmark/run_log.h"

#include <vector>

#include "core/text.h"

namespace gubbins {

namespace {

/// What `error` says, and where it came from: the innermost script that ran, else what the engine names.
benchmark::RunMessage message_of(const LogError &error) {
	benchmark::RunMessage message;
	message.kind = log_kind_of(error.type);
	message.text = utf8_of(error.rationale.is_empty() ? error.code : error.rationale);
	for (int64_t index = 0; index < error.traces.size(); ++index) {
		const godot::Ref<godot::ScriptBacktrace> trace = error.traces[index];
		if (trace.is_valid() && trace->get_frame_count() > 0) {
			message.file = utf8_of(trace->get_frame_file(0));
			message.line = trace->get_frame_line(0);
			message.function = utf8_of(trace->get_frame_function(0));
			return message;
		}
	}
	message.file = utf8_of(error.file);
	message.line = error.line;
	message.function = utf8_of(error.function);
	return message;
}

} // namespace

RunLog &RunLog::shared() {
	static RunLog log;
	return log;
}

void RunLog::add(const std::shared_ptr<benchmark::MessageList> &list) {
	RunLog &log = shared();
	bool first = false;
	{
		const std::scoped_lock hold(log.lock_);
		first = log.lists_.empty();
		log.lists_.push_back(list);
	}
	// Outside the lock, since the listener has one of its own.
	if (first) {
		LogListener::add(log);
	}
}

void RunLog::remove(const std::shared_ptr<benchmark::MessageList> &list) {
	RunLog &log = shared();
	bool last = false;
	{
		const std::scoped_lock hold(log.lock_);
		last = std::erase(log.lists_, list) > 0 && log.lists_.empty();
	}
	if (last) {
		LogListener::remove(log);
	}
}

void RunLog::on_error(const LogError &error) {
	const benchmark::RunMessage message = message_of(error);
	const std::scoped_lock hold(lock_);
	for (const std::shared_ptr<benchmark::MessageList> &list : lists_) {
		list->add(message);
	}
}

} // namespace gubbins
