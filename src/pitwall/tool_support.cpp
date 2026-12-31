#include "pitwall/tool_support.h"

#include <algorithm>

#include "pitwall/reply.h"

namespace gubbins::pitwall {

std::string count_text(std::int64_t count, const char *one, const char *many) {
	return std::to_string(count) + " " + (count == 1 ? one : many);
}

std::string redacted_note(std::int64_t count) {
	return count == 0 ? std::string() : " " + count_text(count, "path or private value was", "paths or private values were") + " rewritten.";
}

ToolAnswer refusal_of(const GameReply &reply) {
	return refusal(reply.code, reply.text);
}

std::string text_field(const GameReply &reply, const char *name) {
	return std::string(reply.fields().text(name).value_or(""));
}

bool has_stopped(const GameReply &state) {
	return state.is_good() ? state.fields().number("silent_ms").has_value() : state.code == code::GAME_ENDED || state.code == remote::code::NOT_ANSWERING;
}

std::int64_t patience_ms(Clock::time_point waits_until) {
	return std::max<std::int64_t>(GameLink::ANSWER_MS, std::chrono::ceil<std::chrono::milliseconds>(waits_until - Clock::now()).count());
}

} // namespace gubbins::pitwall
