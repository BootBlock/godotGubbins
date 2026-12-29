#include "core/platform/machine_memory.h"

#include <array>
#include <cerrno>
#include <cstddef>
#include <string_view>

#include <fcntl.h>
#include <unistd.h>

namespace gubbins::machine_memory {

namespace {

/// The text of the file `path`, as much of it as `buffer` holds, or an empty text where it cannot be read.
template <std::size_t N>
std::string_view text_of(const char *path, std::array<char, N> &buffer) {
	const int file = open(path, O_RDONLY | O_CLOEXEC);
	if (file < 0) {
		return {};
	}
	std::size_t filled = 0;
	while (filled < N) {
		const ssize_t got = ::read(file, buffer.data() + filled, N - filled);
		if (got < 0 && errno == EINTR) {
			continue;
		}
		if (got <= 0) {
			break;
		}
		filled += static_cast<std::size_t>(got);
	}
	close(file);
	return { buffer.data(), filled };
}

} // namespace

logic::MemoryReading read() {
	std::array<char, 8192> meminfo;
	std::array<char, 16> overcommit;
	return logic::MemoryReading::of_meminfo(
			text_of("/proc/meminfo", meminfo), text_of("/proc/sys/vm/overcommit_memory", overcommit));
}

} // namespace gubbins::machine_memory
