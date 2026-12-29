#include "modules/benchmark/logic/message_list.h"

#include <algorithm>

namespace gubbins::benchmark {

void MessageList::add(logic::LogKind kind, const std::string &text, const std::string &place, std::uint64_t frame) {
	const std::scoped_lock hold(lock_);
	found_.work_failed = found_.work_failed || kind == logic::LogKind::SCRIPT_ERROR || kind == logic::LogKind::SHADER_ERROR;
	std::vector<RunMessage> &kept = found_.kept;
	const auto same = std::find_if(kept.begin(), kept.end(), [&](const RunMessage &message) {
		return message.kind == kind && message.text == text && message.place == place;
	});
	if (same != kept.end()) {
		++same->times;
	} else if (kept.size() < MOST_KEPT) {
		kept.push_back({ kind, text, place, frame, 1 });
	} else {
		++found_.not_kept;
	}
}

void MessageList::clear() {
	const std::scoped_lock hold(lock_);
	found_ = Found();
}

MessageList::Found MessageList::found() const {
	const std::scoped_lock hold(lock_);
	return found_;
}

} // namespace gubbins::benchmark
