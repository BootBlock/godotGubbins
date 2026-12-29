#include "core/platform/unseen_process.h"

namespace gubbins::unseen_process {

bool is_supported() {
	return false;
}

std::int32_t start(const std::string & /*program*/, const std::vector<std::string> & /*arguments*/) {
	return -1;
}

bool is_known(std::int32_t /*id*/) {
	return false;
}

std::optional<std::int32_t> exit_code(std::int32_t /*id*/) {
	return std::nullopt;
}

void stop(std::int32_t /*id*/) {}

bool is_unseen() {
	return false;
}

} // namespace gubbins::unseen_process
