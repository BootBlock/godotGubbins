#include "pitwall/platform/child_process.h"

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <mutex>
#include <string_view>

#include "modules/remote/platform/system.h"

extern char **environ;

namespace gubbins::pitwall {

namespace {

/// The array of pointers that the system takes, which ends with a null.
std::vector<char *> pointers_to(std::vector<std::string> &texts) {
	std::vector<char *> pointers;
	pointers.reserve(texts.size() + 1);
	for (std::string &text : texts) {
		pointers.push_back(text.data());
	}
	pointers.push_back(nullptr);
	return pointers;
}

std::vector<std::string> environment_with(const std::vector<std::pair<std::string, std::string>> &added) {
	std::vector<std::string> texts;
	for (char **entry = environ; *entry != nullptr; ++entry) {
		const std::string_view text(*entry);
		if (std::none_of(added.begin(), added.end(), [text](const auto &one) { return text.starts_with(one.first + "="); })) {
			texts.emplace_back(text);
		}
	}
	for (const auto &[name, value] : added) {
		texts.push_back(name + "=" + value);
	}
	return texts;
}

/// What a start does in the new process before the program runs.
struct Actions {
	Actions() {
		posix_spawn_file_actions_init(&files);
		posix_spawnattr_init(&attributes);
	}
	~Actions() {
		posix_spawn_file_actions_destroy(&files);
		posix_spawnattr_destroy(&attributes);
	}
	Actions(const Actions &) = delete;
	Actions &operator=(const Actions &) = delete;

	posix_spawn_file_actions_t files;
	posix_spawnattr_t attributes;
};

} // namespace

struct ChildProcess::Impl {
	std::mutex mutex;
	/// Also the group of all that it starts.
	pid_t id = -1;
	/// Its id is no longer its own once its end was read.
	bool is_read = false;
	int status = 0;

	/// Whether the program itself is gone. Under the mutex.
	bool read_end() {
		if (!is_read) {
			is_read = waitpid(id, &status, WNOHANG) == id;
		}
		return is_read;
	}
};

ChildProcess::ChildProcess(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
ChildProcess::~ChildProcess() = default;

std::unique_ptr<ChildProcess> ChildProcess::start(const Start &start, std::string &problem) {
	Actions actions;
	// Every other descriptor of this program closes as the new one runs.
	posix_spawn_file_actions_addopen(&actions.files, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_addopen(&actions.files, STDOUT_FILENO, start.output.c_str(), O_WRONLY | O_CREAT | O_APPEND, S_IRUSR | S_IWUSR);
	posix_spawn_file_actions_adddup2(&actions.files, STDOUT_FILENO, STDERR_FILENO);
	posix_spawn_file_actions_addchdir_np(&actions.files, start.folder.c_str());
	// A group of its own: a signal of the terminal to this program is not for the game.
	sigset_t defaults;
	sigemptyset(&defaults);
	sigaddset(&defaults, SIGPIPE);
	posix_spawnattr_setsigdefault(&actions.attributes, &defaults);
	posix_spawnattr_setpgroup(&actions.attributes, 0);
	posix_spawnattr_setflags(&actions.attributes, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGDEF);
	std::vector<std::string> arguments = start.command;
	std::vector<std::string> environment = environment_with(start.environment);
	auto impl = std::make_unique<Impl>();
	const int error = posix_spawnp(&impl->id, arguments.front().c_str(), &actions.files, &actions.attributes, pointers_to(arguments).data(),
			pointers_to(environment).data());
	if (error != 0) {
		problem = error == ENOENT ? "The program to start was not found." : std::string("Linux refused the start (") + std::strerror(error) + ").";
		return nullptr;
	}
	return std::unique_ptr<ChildProcess>(new ChildProcess(std::move(impl)));
}

bool ChildProcess::has_ended() {
	const std::lock_guard lock(impl_->mutex);
	return impl_->read_end() && kill(-impl_->id, 0) != 0 && errno == ESRCH;
}

std::optional<std::int64_t> ChildProcess::exit_code() {
	const std::lock_guard lock(impl_->mutex);
	return impl_->read_end() && WIFEXITED(impl_->status) ? std::optional<std::int64_t>(WEXITSTATUS(impl_->status)) : std::nullopt;
}

void ChildProcess::end_all() {
	const std::lock_guard lock(impl_->mutex);
	// While one process of the group lives, no other process can have its id.
	kill(-impl_->id, SIGKILL);
}

struct HeldProcess::Impl {};

HeldProcess::HeldProcess(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
HeldProcess::~HeldProcess() = default;

std::unique_ptr<HeldProcess> HeldProcess::hold(std::int64_t, std::uint64_t) {
	return nullptr;
}

std::optional<std::int64_t> HeldProcess::exit_code() const {
	return std::nullopt;
}

void end_process(std::int64_t id, std::uint64_t start) {
	const pid_t process = static_cast<pid_t>(id);
	const int handle = static_cast<int>(syscall(SYS_pidfd_open, process, 0));
	if (remote::process_start(id) == start) {
		// Through the handle, no later process with the same id can be meant.
		if (handle < 0 || syscall(SYS_pidfd_send_signal, handle, SIGKILL, nullptr, 0) != 0) {
			kill(process, SIGKILL);
		}
	}
	if (handle >= 0) {
		close(handle);
	}
}

} // namespace gubbins::pitwall
