#include "modules/remote/platform/system.h"

#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <utility>

namespace gubbins::remote {

namespace {

/// Makes `folder` for the user alone. Empty where it is not a folder of the user's own that nobody else may open: in
/// `/tmp`, another user can make the name first.
std::string made(std::string folder) {
	struct stat info {};
	if (mkdir(folder.c_str(), S_IRWXU) != 0 && errno != EEXIST) {
		return {};
	}
	if (lstat(folder.c_str(), &info) != 0 || !S_ISDIR(info.st_mode) || info.st_uid != geteuid() ||
			(info.st_mode & (S_IRWXG | S_IRWXO)) != 0) {
		return {};
	}
	return folder;
}

/// Reads all of `descriptor`, at most `most_bytes`.
std::optional<std::string> read_all(int descriptor, std::size_t most_bytes) {
	std::string text;
	char part[4096];
	for (;;) {
		const ssize_t count = read(descriptor, part, sizeof(part));
		if (count < 0 && errno == EINTR) {
			continue;
		}
		if (count < 0 || text.size() + static_cast<std::size_t>(count) > most_bytes) {
			return std::nullopt;
		}
		if (count == 0) {
			return text;
		}
		text.append(part, static_cast<std::size_t>(count));
	}
}

} // namespace

bool random_bytes(TokenBytes &bytes) {
	// So few bytes come whole or not at all, once the system has its first randomness.
	ssize_t count = -1;
	do {
		count = getrandom(bytes.data(), bytes.size(), 0);
	} while (count < 0 && errno == EINTR);
	return count == static_cast<ssize_t>(bytes.size());
}

std::string private_folder() {
	const std::string user = std::to_string(geteuid());
	const char *named = std::getenv("XDG_RUNTIME_DIR");
	// A container may name a folder that is not there, and `su` leaves the name of another user's folder.
	if (named != nullptr && named[0] == '/') {
		if (std::string folder = made(std::string(named) + "/godotGubbins"); !folder.empty()) {
			return folder;
		}
	}
	// A client may start the program with few variables, and the game has them all: both must find one folder.
	if (std::string folder = made("/run/user/" + user + "/godotGubbins"); !folder.empty()) {
		return folder;
	}
	return made("/tmp/godotGubbins-" + user);
}

std::string private_subfolder(const std::string &folder, std::string_view name) {
	return folder.empty() ? std::string() : made(folder + "/" + std::string(name));
}

std::string socket_address(const std::string &folder, std::string_view /*id*/, std::string_view random) {
	// Short: the system takes 107 characters.
	return folder + "/" + std::string(random) + ".sock";
}

void remove_dead_socket(const std::string &folder, const std::string &address) {
	struct stat info {};
	if (address.starts_with(folder + "/") && address.find('/', folder.size() + 1) == std::string::npos &&
			lstat(address.c_str(), &info) == 0 && S_ISSOCK(info.st_mode)) {
		unlink(address.c_str());
	}
}

bool write_private_file(const std::string &path, std::string_view text) {
	const std::string draft = path + "." + std::to_string(getpid()) + ".tmp";
	const int descriptor = open(draft.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, S_IRUSR | S_IWUSR);
	if (descriptor < 0) {
		return false;
	}
	bool whole = true;
	while (whole && !text.empty()) {
		const ssize_t count = write(descriptor, text.data(), text.size());
		if (count >= 0) {
			text.remove_prefix(static_cast<std::size_t>(count));
		} else {
			whole = errno == EINTR;
		}
	}
	whole = close(descriptor) == 0 && whole;
	if (whole && std::rename(draft.c_str(), path.c_str()) == 0) {
		return true;
	}
	unlink(draft.c_str());
	return false;
}

std::optional<std::string> read_file(const std::string &path, std::size_t most_bytes) {
	const int descriptor = open(path.c_str(), O_RDONLY | O_CLOEXEC);
	if (descriptor < 0) {
		return std::nullopt;
	}
	std::optional<std::string> text = read_all(descriptor, most_bytes);
	close(descriptor);
	return text;
}

std::vector<std::string> command_line() {
	const std::string text = read_file("/proc/self/cmdline", std::size_t{ 4 } << 20).value_or(std::string());
	std::vector<std::string> arguments;
	// A zero byte ends each one.
	for (std::size_t at = 0; at < text.size();) {
		const std::size_t end = std::min(text.find('\0', at), text.size());
		arguments.push_back(text.substr(at, end - at));
		at = end + 1;
	}
	return arguments;
}

void end_own_process() {
	kill(getpid(), SIGKILL);
}

std::int64_t own_process_id() {
	return getpid();
}

std::optional<std::uint64_t> process_start(std::int64_t id) {
	const std::optional<std::string> stat = read_file("/proc/" + std::to_string(id) + "/stat", 4096);
	// The name of the process, in parentheses, may have spaces and parentheses of its own.
	const std::size_t name_end = stat.has_value() ? stat->rfind(')') : std::string::npos;
	if (name_end == std::string::npos) {
		return std::nullopt;
	}
	// Field 3, the state, follows the name. Field 22 is the start.
	std::size_t at = name_end + 2;
	if (at >= stat->size() || (*stat)[at] == 'Z' || (*stat)[at] == 'X') {
		return std::nullopt;
	}
	for (int field = 3; field < 22; ++field) {
		at = stat->find(' ', at);
		if (at == std::string::npos) {
			return std::nullopt;
		}
		++at;
	}
	std::uint64_t start = 0;
	const std::from_chars_result read = std::from_chars(stat->data() + at, stat->data() + stat->size(), start);
	return read.ec == std::errc() ? std::optional(start) : std::nullopt;
}

std::optional<std::vector<SystemDialog>> system_dialogs() {
	// Another program shows it (zenity, kdialog), and no system-wide list says for whom.
	return std::nullopt;
}

void name_this_thread(const char *name) {
	pthread_setname_np(pthread_self(), name);
}

} // namespace gubbins::remote
