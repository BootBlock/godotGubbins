#include "modules/remote/platform/local_socket.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <deque>
#include <utility>
#include <vector>

#include "modules/remote/platform/windows_text.h"

#include <aclapi.h>
#include <sddl.h>

namespace gubbins::remote {

namespace {

using Clock = std::chrono::steady_clock;

constexpr std::size_t BUFFER_BYTES = std::size_t{ 32 } << 10;

/// What the completion port gives for a `wake`. Every other packet has the operation that ended.
constexpr ULONG_PTR WAKE_KEY = 1;
constexpr ULONG_PTR PIPE_KEY = 2;

/// The user that runs this process.
class OwnUser {
public:
	OwnUser() {
		HANDLE token = nullptr;
		if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token) == 0) {
			return;
		}
		DWORD size = 0;
		is_known_ = GetTokenInformation(token, TokenUser, data_.data(), static_cast<DWORD>(data_.size()), &size) != 0;
		CloseHandle(token);
	}
	/// Null where the system does not say.
	PSID sid() { return is_known_ ? reinterpret_cast<TOKEN_USER *>(data_.data())->User.Sid : nullptr; }

private:
	alignas(TOKEN_USER) std::array<unsigned char, sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE> data_{};
	bool is_known_ = false;
};

/// The security of the pipe: owned by the user that runs this process, with all rights for that user and none for
/// anybody else.
class OwnerOnly {
public:
	OwnerOnly() {
		OwnUser user;
		wchar_t *sid = nullptr;
		if (user.sid() != nullptr && ConvertSidToStringSidW(user.sid(), &sid) != 0) {
			// The owner is named, because that of an elevated process would be the group of administrators.
			const std::wstring rights = std::wstring(L"O:") + sid + L"D:P(A;;GA;;;" + sid + L")";
			ConvertStringSecurityDescriptorToSecurityDescriptorW(
					rights.c_str(), SDDL_REVISION_1, &attributes_.lpSecurityDescriptor, nullptr);
			LocalFree(sid);
		}
	}
	~OwnerOnly() { LocalFree(attributes_.lpSecurityDescriptor); }
	OwnerOnly(const OwnerOnly &) = delete;
	OwnerOnly &operator=(const OwnerOnly &) = delete;

	/// Null where the list could not be made: a pipe with no list of its own would be open to others.
	SECURITY_ATTRIBUTES *get() { return attributes_.lpSecurityDescriptor == nullptr ? nullptr : &attributes_; }

private:
	/// No handle that it makes is inherited.
	SECURITY_ATTRIBUTES attributes_{ sizeof(SECURITY_ATTRIBUTES), nullptr, FALSE };
};

/// Whether the user that runs this process owns `pipe`. Pipe names are no secret on the machine, so another user can
/// take the name of a game that ended. Only an administrator can make a pipe that somebody else owns.
bool is_own_pipe(HANDLE pipe) {
	OwnUser user;
	PSID owner = nullptr;
	PSECURITY_DESCRIPTOR descriptor = nullptr;
	const bool is_own = user.sid() != nullptr &&
			GetSecurityInfo(pipe, SE_KERNEL_OBJECT, OWNER_SECURITY_INFORMATION, &owner, nullptr, nullptr, nullptr,
					&descriptor) == ERROR_SUCCESS &&
			EqualSid(owner, user.sid()) != 0;
	LocalFree(descriptor);
	return is_own;
}

struct Operation {
	/// First, so the completion port's pointer to it is the pointer to the operation.
	OVERLAPPED overlapped{};
	/// The place of its pipe in the list.
	std::size_t place = 0;
	enum class Kind : std::uint8_t {
		CONNECT,
		READ,
		WRITE,
	} kind = Kind::CONNECT;
	/// Whether the operating system still holds `overlapped` and the buffer.
	bool pending = false;
};

struct Pipe {
	HANDLE handle = INVALID_HANDLE_VALUE;
	enum class State : std::uint8_t {
		LISTENING,
		OPEN,
		CLOSING, ///< `close` was called: the last bytes go out, and what comes is dropped.
		ENDING, ///< Cancelled: the pipe is free again when no operation is pending.
		BROKEN, ///< It could not listen again.
	} state = State::BROKEN;
	ConnectionId id = 0;
	Operation connect;
	Operation read;
	Operation write;
	/// What `send` could not send: ends inside the next completion or the next `wait`.
	bool failed = false;
	std::deque<std::string> waiting;
	std::size_t waiting_bytes = 0;
	/// The bytes of the first waiting piece that are out.
	std::size_t sent = 0;
	/// When the reader is given up: it took nothing for too long, or its connection is closing.
	Clock::time_point deadline = Clock::time_point::max();
	std::array<char, BUFFER_BYTES> buffer{};

	bool is_open() const { return state == State::OPEN || state == State::CLOSING; }
};

} // namespace

struct LocalSocket::Impl {
	std::wstring name;
	HANDLE port = nullptr;
	std::atomic<bool> woken{ false };
	std::chrono::milliseconds stalled{};
	ConnectionId last_id = 0;
	/// Each pipe stays where it is while an operation of it is pending.
	std::vector<std::unique_ptr<Pipe>> pipes;

	~Impl() {
		for (const std::unique_ptr<Pipe> &pipe : pipes) {
			CancelIoEx(pipe->handle, nullptr);
		}
		const auto is_pending = [](const std::unique_ptr<Pipe> &pipe) {
			return pipe->connect.pending || pipe->read.pending || pipe->write.pending;
		};
		while (std::any_of(pipes.begin(), pipes.end(), is_pending)) {
			DWORD bytes = 0;
			ULONG_PTR key = 0;
			OVERLAPPED *done = nullptr;
			GetQueuedCompletionStatus(port, &bytes, &key, &done, INFINITE);
			if (done != nullptr) {
				reinterpret_cast<Operation *>(done)->pending = false;
			}
		}
		for (const std::unique_ptr<Pipe> &pipe : pipes) {
			CloseHandle(pipe->handle);
		}
		if (port != nullptr) {
			CloseHandle(port);
		}
	}

	/// Makes one more pipe of the name and listens at it. The first must be the first of all processes, so nobody else
	/// can hold the name.
	bool add_pipe() {
		OwnerOnly owner;
		if (owner.get() == nullptr) {
			return false;
		}
		const DWORD first = pipes.empty() ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0;
		const HANDLE handle = CreateNamedPipeW(name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | first,
				PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
				static_cast<DWORD>(MOST_CONNECTIONS), static_cast<DWORD>(BUFFER_BYTES), static_cast<DWORD>(BUFFER_BYTES), 0,
				owner.get());
		if (handle == INVALID_HANDLE_VALUE) {
			return false;
		}
		if (CreateIoCompletionPort(handle, port, PIPE_KEY, 0) == nullptr) {
			CloseHandle(handle);
			return false;
		}
		auto pipe = std::make_unique<Pipe>();
		pipe->handle = handle;
		pipe->read.kind = Operation::Kind::READ;
		pipe->write.kind = Operation::Kind::WRITE;
		pipe->connect.place = pipe->read.place = pipe->write.place = pipes.size();
		pipes.push_back(std::move(pipe));
		start_listening(*pipes.back());
		return pipes.back()->state == Pipe::State::LISTENING;
	}

	void start_listening(Pipe &pipe) {
		pipe.state = Pipe::State::LISTENING;
		pipe.connect.overlapped = {};
		pipe.connect.pending = true;
		// A client may come, or come and go, before this call.
		for (int attempt = 0; attempt < 16; ++attempt) {
			if (ConnectNamedPipe(pipe.handle, &pipe.connect.overlapped) != 0) {
				return;
			}
			const DWORD error = GetLastError();
			if (error == ERROR_IO_PENDING) {
				return;
			}
			if (error == ERROR_PIPE_CONNECTED) {
				// It is not an error, but its status is in the record, where `wait` would take it for one.
				pipe.connect.overlapped = {};
				if (PostQueuedCompletionStatus(port, 0, PIPE_KEY, &pipe.connect.overlapped) != 0) {
					return;
				}
			}
			DisconnectNamedPipe(pipe.handle);
		}
		pipe.connect.pending = false;
		pipe.state = Pipe::State::BROKEN;
	}

	Pipe *find(ConnectionId id) {
		for (const std::unique_ptr<Pipe> &pipe : pipes) {
			if (pipe->is_open() && pipe->id == id) {
				return pipe.get();
			}
		}
		return nullptr;
	}

	static void start_reading(Pipe &pipe) {
		pipe.read.overlapped = {};
		pipe.read.pending = ReadFile(pipe.handle, pipe.buffer.data(), static_cast<DWORD>(pipe.buffer.size()), nullptr,
									&pipe.read.overlapped) != 0 ||
				GetLastError() == ERROR_IO_PENDING;
		pipe.failed = pipe.failed || !pipe.read.pending;
	}

	/// Sends the first waiting piece where nothing is on its way.
	void start_writing(Pipe &pipe) const {
		if (pipe.write.pending || pipe.waiting.empty() || pipe.failed) {
			return;
		}
		const std::string_view rest = std::string_view(pipe.waiting.front()).substr(pipe.sent);
		pipe.write.overlapped = {};
		pipe.write.pending =
				WriteFile(pipe.handle, rest.data(), static_cast<DWORD>(rest.size()), nullptr, &pipe.write.overlapped) != 0 ||
				GetLastError() == ERROR_IO_PENDING;
		pipe.failed = !pipe.write.pending;
		if (pipe.state == Pipe::State::OPEN) {
			pipe.deadline = Clock::now() + stalled;
		}
	}

	void end(Pipe &pipe, SocketEvents &events) {
		pipe.state = Pipe::State::ENDING;
		pipe.deadline = Clock::time_point::max();
		CancelIoEx(pipe.handle, nullptr);
		events.on_closed(pipe.id);
		free_if_idle(pipe);
	}

	void free_if_idle(Pipe &pipe) {
		if (pipe.read.pending || pipe.write.pending) {
			return;
		}
		pipe.waiting.clear();
		pipe.waiting_bytes = 0;
		pipe.sent = 0;
		pipe.failed = false;
		DisconnectNamedPipe(pipe.handle);
		start_listening(pipe);
	}

	void complete(Operation &operation, bool succeeded, std::size_t bytes, SocketEvents &events) {
		Pipe &pipe = *pipes[operation.place];
		operation.pending = false;
		if (pipe.state == Pipe::State::ENDING) {
			free_if_idle(pipe);
			return;
		}
		if (operation.kind == Operation::Kind::CONNECT) {
			if (!succeeded) {
				DisconnectNamedPipe(pipe.handle);
				start_listening(pipe);
				return;
			}
			pipe.state = Pipe::State::OPEN;
			pipe.id = ++last_id;
			// The next client finds a pipe that listens. Where none can be made, the next `wait` tries again.
			events.on_open(pipe.id);
			start_reading(pipe);
			return;
		}
		if (!succeeded) {
			pipe.failed = true;
			return;
		}
		if (operation.kind == Operation::Kind::READ) {
			if (pipe.state == Pipe::State::OPEN && bytes > 0) {
				events.on_bytes(pipe.id, std::string_view(pipe.buffer.data(), bytes));
			}
			start_reading(pipe);
			return;
		}
		pipe.sent += bytes;
		pipe.waiting_bytes -= bytes;
		if (pipe.sent == pipe.waiting.front().size()) {
			pipe.waiting.pop_front();
			pipe.sent = 0;
		}
		if (pipe.state == Pipe::State::OPEN) {
			pipe.deadline = Clock::time_point::max();
		}
		start_writing(pipe);
	}

	/// Ends what failed or took too long, and keeps one pipe that listens.
	void settle(SocketEvents &events) {
		const Clock::time_point now = Clock::now();
		for (const std::unique_ptr<Pipe> &pipe : pipes) {
			if (pipe->is_open() && (pipe->failed || now >= pipe->deadline)) {
				end(*pipe, events);
			} else if (pipe->state == Pipe::State::BROKEN) {
				start_listening(*pipe);
			}
		}
		const bool listens = std::any_of(pipes.begin(), pipes.end(), [](const std::unique_ptr<Pipe> &pipe) {
			return pipe->state == Pipe::State::LISTENING || pipe->state == Pipe::State::ENDING;
		});
		if (!listens && pipes.size() < MOST_CONNECTIONS) {
			add_pipe();
		}
	}

	DWORD wait_ms(std::int64_t timeout_ms) const {
		std::int64_t limit = timeout_ms;
		const Clock::time_point now = Clock::now();
		for (const std::unique_ptr<Pipe> &pipe : pipes) {
			if (!pipe->is_open()) {
				continue;
			}
			std::int64_t left = -1;
			if (pipe->failed) {
				left = 0;
			} else if (pipe->deadline != Clock::time_point::max()) {
				left = std::max<std::int64_t>(
						0, std::chrono::ceil<std::chrono::milliseconds>(pipe->deadline - now).count());
			}
			if (left >= 0 && (limit < 0 || left < limit)) {
				limit = left;
			}
		}
		return limit < 0 ? INFINITE : static_cast<DWORD>(std::min<std::int64_t>(limit, INFINITE - 1));
	}
};

LocalSocket::LocalSocket(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
LocalSocket::~LocalSocket() = default;

std::unique_ptr<LocalSocket> LocalSocket::listen(
		const std::string &address, std::string &problem, std::int64_t stalled_ms) {
	auto impl = std::make_unique<Impl>();
	impl->stalled = std::chrono::milliseconds(stalled_ms);
	impl->name = wide_of(address);
	impl->port = CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, 1);
	if (impl->port == nullptr || !impl->add_pipe()) {
		problem = "Windows did not open the pipe (error " + std::to_string(GetLastError()) + ").";
		return nullptr;
	}
	return std::unique_ptr<LocalSocket>(new LocalSocket(std::move(impl)));
}

void LocalSocket::wait(std::int64_t timeout_ms, SocketEvents &events) {
	std::array<OVERLAPPED_ENTRY, 16> entries{};
	ULONG count = 0;
	const BOOL any = GetQueuedCompletionStatusEx(impl_->port, entries.data(), static_cast<ULONG>(entries.size()), &count,
			impl_->wait_ms(timeout_ms), FALSE);
	for (ULONG index = 0; any != 0 && index < count; ++index) {
		const OVERLAPPED_ENTRY &entry = entries[index];
		if (entry.lpCompletionKey == WAKE_KEY) {
			impl_->woken.store(false, std::memory_order_release);
			continue;
		}
		// `Internal` is the status of the operation. The pipe's own state decides what a failure means.
		impl_->complete(*reinterpret_cast<Operation *>(entry.lpOverlapped), entry.lpOverlapped->Internal == 0,
				entry.dwNumberOfBytesTransferred, events);
	}
	impl_->settle(events);
}

void LocalSocket::send(ConnectionId connection, std::string bytes) {
	Pipe *pipe = impl_->find(connection);
	if (pipe == nullptr || pipe->state != Pipe::State::OPEN || pipe->failed || bytes.empty()) {
		return;
	}
	pipe->waiting_bytes += bytes.size();
	if (pipe->waiting_bytes > MOST_WAITING_BYTES) {
		pipe->failed = true;
		return;
	}
	pipe->waiting.push_back(std::move(bytes));
	impl_->start_writing(*pipe);
}

void LocalSocket::close(ConnectionId connection) {
	Pipe *pipe = impl_->find(connection);
	if (pipe != nullptr && pipe->state == Pipe::State::OPEN) {
		pipe->state = Pipe::State::CLOSING;
		pipe->deadline = Clock::now() + std::chrono::milliseconds(CLOSING_MS);
	}
}

void LocalSocket::wake() noexcept {
	if (!impl_->woken.exchange(true, std::memory_order_acq_rel)) {
		PostQueuedCompletionStatus(impl_->port, 0, WAKE_KEY, nullptr);
	}
}

struct LocalClient::Impl {
	HANDLE pipe = INVALID_HANDLE_VALUE;
	HANDLE event = nullptr;

	~Impl() {
		if (event != nullptr) {
			CloseHandle(event);
		}
		if (pipe != INVALID_HANDLE_VALUE) {
			CloseHandle(pipe);
		}
	}

	/// Waits for what `started` began, and takes it back at the limit. Answers whether it moved `bytes`, and where it did
	/// not, whether the limit ended it.
	bool finish(bool started, OVERLAPPED &overlapped, std::int64_t timeout_ms, DWORD &bytes, bool &timed_out) const {
		timed_out = false;
		if (!started && GetLastError() != ERROR_IO_PENDING) {
			return false;
		}
		if (WaitForSingleObject(event, static_cast<DWORD>(timeout_ms)) != WAIT_OBJECT_0) {
			timed_out = true;
			CancelIoEx(pipe, &overlapped);
		}
		// What ended before it was taken back counts as moved.
		return GetOverlappedResult(pipe, &overlapped, &bytes, TRUE) != 0;
	}
};

LocalClient::LocalClient(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
LocalClient::~LocalClient() = default;

std::unique_ptr<LocalClient> LocalClient::connect(const std::string &address, std::int64_t timeout_ms) {
	auto impl = std::make_unique<Impl>();
	const std::wstring name = wide_of(address);
	const Clock::time_point deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
	for (;;) {
		// The game may not act as this user: it learns who connects, and no more.
		impl->pipe = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
				FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
		if (impl->pipe != INVALID_HANDLE_VALUE) {
			break;
		}
		const auto left = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count();
		// A wait of 0 would mean the pipe's own default.
		if (GetLastError() != ERROR_PIPE_BUSY || left <= 0 || WaitNamedPipeW(name.c_str(), static_cast<DWORD>(left)) == 0) {
			return nullptr;
		}
	}
	impl->event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	if (impl->event == nullptr || !is_own_pipe(impl->pipe)) {
		return nullptr;
	}
	return std::unique_ptr<LocalClient>(new LocalClient(std::move(impl)));
}

bool LocalClient::send(std::string_view bytes, std::int64_t timeout_ms) {
	const Clock::time_point deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
	while (!bytes.empty()) {
		OVERLAPPED overlapped{};
		overlapped.hEvent = impl_->event;
		const auto left = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count();
		DWORD sent = 0;
		bool timed_out = false;
		const bool started = WriteFile(impl_->pipe, bytes.data(), static_cast<DWORD>(std::min<std::size_t>(bytes.size(), BUFFER_BYTES)),
									 nullptr, &overlapped) != 0;
		if (!impl_->finish(started, overlapped, std::max<std::int64_t>(0, left), sent, timed_out)) {
			return false;
		}
		bytes.remove_prefix(sent);
	}
	return true;
}

LocalClient::Received LocalClient::receive(std::string &out, std::int64_t timeout_ms) {
	std::array<char, BUFFER_BYTES> buffer;
	OVERLAPPED overlapped{};
	overlapped.hEvent = impl_->event;
	DWORD bytes = 0;
	bool timed_out = false;
	const bool started =
			ReadFile(impl_->pipe, buffer.data(), static_cast<DWORD>(buffer.size()), nullptr, &overlapped) != 0;
	if (impl_->finish(started, overlapped, timeout_ms, bytes, timed_out)) {
		out.append(buffer.data(), bytes);
		return Received::BYTES;
	}
	return timed_out ? Received::TIMED_OUT : Received::CLOSED;
}

} // namespace gubbins::remote
