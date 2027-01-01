#include "modules/remote/logic/change_time.h"

#include "modules/remote/logic/json.h"

namespace gubbins::remote {

std::string read_change_time(const JsonObject &arguments, ChangeTime &time) {
	time.most_s = arguments.number("most_s").value_or(ChangeTime::DEFAULT_MOST_S);
	if (time.most_s < 1 || time.most_s > ChangeTime::HIGHEST_MOST_S) {
		return "`most_s` is from 1 to " + std::to_string(ChangeTime::HIGHEST_MOST_S) + ".";
	}
	time.keep_s = arguments.number("keep_s").value_or(time.most_s);
	if (time.keep_s < 1 || time.keep_s > time.most_s) {
		return "`keep_s` is from 1 to " + std::to_string(time.most_s) + ", the longest time that the user allows.";
	}
	return {};
}

} // namespace gubbins::remote
