#include "pitwall/platform/file_space.h"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>

namespace gubbins::pitwall {

bool free_file_start(const std::string &path, std::uint64_t bytes) {
	const int descriptor = open(path.c_str(), O_WRONLY | O_CLOEXEC | O_NOFOLLOW);
	if (descriptor < 0) {
		return false;
	}
	int result = 0;
	do {
		result = fallocate(descriptor, FALLOC_FL_PUNCH_HOLE | FALLOC_FL_KEEP_SIZE, 0, static_cast<off_t>(bytes));
	} while (result != 0 && errno == EINTR);
	close(descriptor);
	return result == 0;
}

} // namespace gubbins::pitwall
