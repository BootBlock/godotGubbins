#include "modules/benchmark/logic/message_list.h"

#include <algorithm>
#include <utility>

namespace gubbins::benchmark {

namespace {

bool stops_work(logic::LogKind kind) {
	return kind == logic::LogKind::SCRIPT_ERROR || kind == logic::LogKind::SHADER_ERROR;
}

} // namespace

void MessageList::add(RunMessage message) {
	message.frame = frame_.load(std::memory_order_relaxed);
	message.times = 1;
	const bool stops = stops_work(message.kind);
	const std::scoped_lock hold(lock_);
	found_.work_failed = found_.work_failed || stops;
	std::vector<RunMessage> &kept = found_.kept;
	const auto same = std::find_if(kept.begin(), kept.end(), [&](const RunMessage &other) {
		return other.kind == message.kind && other.line == message.line && other.text == message.text && other.file == message.file &&
				other.function == message.function;
	});
	if (same != kept.end()) {
		++same->times;
		same->frame = same->frame == 0 ? message.frame : same->frame;
		return;
	}
	const auto alike = std::count_if(kept.begin(), kept.end(), [&](const RunMessage &other) { return stops_work(other.kind) == stops; });
	if (static_cast<std::size_t>(alike) < MOST_KEPT) {
		kept.push_back(std::move(message));
	} else {
		++found_.not_kept;
	}
}

MessageList::Found MessageList::found() const {
	const std::scoped_lock hold(lock_);
	return found_;
}

} // namespace gubbins::benchmark
