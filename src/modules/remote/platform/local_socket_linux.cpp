#include "modules/remote/platform/local_socket.h"

#include <fcntl.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <deque>
#include <utility>
#include <vector>

namespace gubbins::remote {

namespace {

using Clock = std::chrono::steady_clock;

constexpr std::size_t BUFFER_BYTES = std::size_t{ 32 } << 10;
/// How long the socket takes no client after the system had no descriptor for one. The client still waits, so to ask
/// again at once would never sleep.
constexpr std::chrono::milliseconds NO_DESCRIPTOR_PAUSE{ 1'000 };

/// A descriptor that closes with its owner.
class Descriptor {
public:
	explicit Descriptor(int value = -1) : value_(value) {}
	Descriptor(Descriptor &&other) noexcept : value_(std::exchange(other.value_, -1)) {}
	Descriptor &operator=(Descriptor &&other) noexcept {
		std::swap(value_, other.value_);
		return *this;
	}
	~Descriptor() {
		if (value_ >= 0) {
			::close(value_);
		}
	}
	int get() const { return value_; }

private:
	int value_;
};

/// The address in the form the system takes, or false where it is too long for it.
bool fill_address(const std::string &path, sockaddr_un &address) {
	address = {};
	address.sun_family = AF_UNIX;
	if (path.empty() || path.size() >= sizeof(address.sun_path)) {
		return false;
	}
	std::memcpy(address.sun_path, path.data(), path.size());
	return true;
}

/// Whether the user that runs this process also runs the other end.
bool is_same_user(int descriptor) {
	ucred peer{};
	socklen_t size = sizeof(peer);
	return getsockopt(descriptor, SOL_SOCKET, SO_PEERCRED, &peer, &size) == 0 && peer.uid == geteuid();
}

/// The milliseconds to `deadline`, for `poll`.
int milliseconds_to(Clock::time_point deadline) {
	const auto left = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count();
	return static_cast<int>(std::clamp<decltype(left)>(left, 0, 1 << 30));
}

struct Connection {
	Descriptor descriptor;
	ConnectionId id = 0;
	/// `close` was called: the last bytes go out, and what comes is dropped.
	bool closing = false;
	bool failed = false;
	std::deque<std::string> waiting;
	std::size_t waiting_bytes = 0;
	/// The bytes of the first waiting piece that are out.
	std::size_t sent = 0;
	/// When the reader is given up: it took nothing for too long, or its connection is closing.
	Clock::time_point deadline = Clock::time_point::max();

	/// Sends what the reader has room for.
	void write(std::chrono::milliseconds stalled) {
		while (!waiting.empty() && !failed) {
			const std::string_view rest = std::string_view(waiting.front()).substr(sent);
			const ssize_t count = ::send(descriptor.get(), rest.data(), rest.size(), MSG_NOSIGNAL | MSG_DONTWAIT);
			if (count < 0) {
				if (errno == EINTR) {
					continue;
				}
				failed = errno != EAGAIN && errno != EWOULDBLOCK;
				if (!failed && !closing && deadline == Clock::time_point::max()) {
					deadline = Clock::now() + stalled;
				}
				return;
			}
			sent += static_cast<std::size_t>(count);
			waiting_bytes -= static_cast<std::size_t>(count);
			if (sent == waiting.front().size()) {
				waiting.pop_front();
				sent = 0;
			}
			if (!closing) {
				deadline = Clock::time_point::max();
			}
		}
	}
};

} // namespace

struct LocalSocket::Impl {
	std::string path;
	Descriptor listener;
	Descriptor waker;
	std::chrono::milliseconds stalled{};
	ConnectionId last_id = 0;
	/// When the socket takes clients again.
	Clock::time_point accepts_from = Clock::time_point::min();
	/// Reserved for the most connections, so one keeps its place while it is served.
	std::vector<Connection> connections;
	std::array<char, BUFFER_BYTES> buffer{};

	~Impl() {
		if (listener.get() >= 0) {
			unlink(path.c_str());
		}
	}

	Connection *find(ConnectionId id) {
		for (Connection &connection : connections) {
			if (connection.id == id) {
				return &connection;
			}
		}
		return nullptr;
	}

	void accept_clients(SocketEvents &events) {
		for (;;) {
			Descriptor client(accept4(listener.get(), nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK));
			if (client.get() < 0) {
				if (errno == EINTR || errno == ECONNABORTED) {
					continue;
				}
				if (errno != EAGAIN && errno != EWOULDBLOCK) {
					accepts_from = Clock::now() + NO_DESCRIPTOR_PAUSE;
				}
				return;
			}
			// A client of another user, or one too many, is let go at once.
			if (!is_same_user(client.get()) || connections.size() == MOST_CONNECTIONS) {
				continue;
			}
			Connection connection;
			connection.descriptor = std::move(client);
			connection.id = ++last_id;
			connections.push_back(std::move(connection));
			events.on_open(connections.back().id);
		}
	}

	/// One read for each turn, so no client keeps the others waiting.
	void read(Connection &connection, SocketEvents &events) {
		const ssize_t count = recv(connection.descriptor.get(), buffer.data(), buffer.size(), MSG_DONTWAIT);
		if (count > 0) {
			if (!connection.closing) {
				events.on_bytes(connection.id, std::string_view(buffer.data(), static_cast<std::size_t>(count)));
			}
		} else if (count == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
			connection.failed = true;
		}
	}

	void settle(SocketEvents &events) {
		const Clock::time_point now = Clock::now();
		for (std::size_t index = connections.size(); index-- > 0;) {
			if (connections[index].failed || now >= connections[index].deadline) {
				const ConnectionId id = connections[index].id;
				connections.erase(connections.begin() + static_cast<std::ptrdiff_t>(index));
				events.on_closed(id);
			}
		}
	}
};

LocalSocket::LocalSocket(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
LocalSocket::~LocalSocket() = default;

std::unique_ptr<LocalSocket> LocalSocket::listen(
		const std::string &address, std::string &problem, std::int64_t stalled_ms) {
	auto impl = std::make_unique<Impl>();
	impl->stalled = std::chrono::milliseconds(stalled_ms);
	impl->path = address;
	impl->connections.reserve(MOST_CONNECTIONS);
	sockaddr_un name{};
	if (!fill_address(address, name)) {
		problem = "The path of the socket is too long for Linux.";
		return nullptr;
	}
	Descriptor listener(socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
	impl->waker = Descriptor(eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK));
	if (listener.get() < 0 || impl->waker.get() < 0 ||
			bind(listener.get(), reinterpret_cast<const sockaddr *>(&name), sizeof(name)) != 0) {
		problem = std::string("Linux did not open the socket (") + std::strerror(errno) + ").";
		return nullptr;
	}
	// From here on the file is this socket's own, and goes with it.
	impl->listener = std::move(listener);
	if (chmod(address.c_str(), S_IRUSR | S_IWUSR) != 0 ||
			::listen(impl->listener.get(), static_cast<int>(MOST_CONNECTIONS)) != 0) {
		problem = std::string("Linux did not open the socket (") + std::strerror(errno) + ").";
		return nullptr;
	}
	return std::unique_ptr<LocalSocket>(new LocalSocket(std::move(impl)));
}

void LocalSocket::wait(std::int64_t timeout_ms, SocketEvents &events) {
	constexpr std::size_t WAKER = 0;
	constexpr std::size_t LISTENER = 1;
	constexpr std::size_t FIRST = 2;
	std::array<pollfd, FIRST + MOST_CONNECTIONS> polled{};
	std::array<ConnectionId, MOST_CONNECTIONS> ids{};
	Clock::time_point deadline = Clock::time_point::max();
	if (timeout_ms >= 0) {
		deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
	}
	const bool accepts = Clock::now() >= impl_->accepts_from;
	if (!accepts) {
		deadline = std::min(deadline, impl_->accepts_from);
	}
	polled[WAKER] = { impl_->waker.get(), POLLIN, 0 };
	// `poll` passes over a descriptor below 0.
	polled[LISTENER] = { accepts ? impl_->listener.get() : -1, POLLIN, 0 };
	const std::size_t count = impl_->connections.size();
	for (std::size_t index = 0; index < count; ++index) {
		const Connection &connection = impl_->connections[index];
		const int wanted = POLLIN | (connection.waiting.empty() ? 0 : POLLOUT);
		polled[FIRST + index] = { connection.descriptor.get(), static_cast<short>(wanted), 0 };
		ids[index] = connection.id;
		deadline = std::min(deadline, connection.failed ? Clock::time_point::min() : connection.deadline);
	}
	int limit = -1;
	if (deadline == Clock::time_point::min()) {
		limit = 0;
	} else if (deadline != Clock::time_point::max()) {
		limit = milliseconds_to(deadline);
	}
	if (poll(polled.data(), FIRST + count, limit) > 0) {
		if (polled[WAKER].revents != 0) {
			std::uint64_t times = 0;
			[[maybe_unused]] const ssize_t ignored = ::read(impl_->waker.get(), &times, sizeof(times));
		}
		for (std::size_t index = 0; index < count; ++index) {
			const int came = polled[FIRST + index].revents;
			Connection *connection = came != 0 ? impl_->find(ids[index]) : nullptr;
			if (connection == nullptr) {
				continue;
			}
			if ((came & POLLOUT) != 0) {
				connection->write(impl_->stalled);
			}
			if ((came & ~POLLOUT) != 0) {
				impl_->read(*connection, events);
			}
		}
		// Ended first, so their places are free for the clients that wait.
		impl_->settle(events);
		if (polled[LISTENER].revents != 0) {
			impl_->accept_clients(events);
		}
	}
	impl_->settle(events);
}

void LocalSocket::send(ConnectionId connection, std::string bytes) {
	Connection *found = impl_->find(connection);
	if (found == nullptr || found->closing || found->failed || bytes.empty()) {
		return;
	}
	found->waiting_bytes += bytes.size();
	if (found->waiting_bytes > MOST_WAITING_BYTES) {
		found->failed = true;
		return;
	}
	found->waiting.push_back(std::move(bytes));
	if (found->waiting.size() == 1) {
		found->write(impl_->stalled);
	}
}

void LocalSocket::close(ConnectionId connection) {
	Connection *found = impl_->find(connection);
	if (found != nullptr && !found->closing) {
		found->closing = true;
		found->deadline = Clock::now() + std::chrono::milliseconds(CLOSING_MS);
	}
}

void LocalSocket::wake() noexcept {
	const std::uint64_t once = 1;
	[[maybe_unused]] const ssize_t ignored = ::write(impl_->waker.get(), &once, sizeof(once));
}

struct LocalClient::Impl {
	Descriptor descriptor;

	/// Waits until the socket can do one of `events`, or until `deadline`.
	bool wait(int events, Clock::time_point deadline) const {
		for (;;) {
			pollfd polled{ descriptor.get(), static_cast<short>(events), 0 };
			const int ready = poll(&polled, 1, milliseconds_to(deadline));
			if (ready >= 0 || errno != EINTR) {
				return ready > 0;
			}
		}
	}
};

LocalClient::LocalClient(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
LocalClient::~LocalClient() = default;

std::unique_ptr<LocalClient> LocalClient::connect(const std::string &address, std::int64_t timeout_ms) {
	const Clock::time_point deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
	sockaddr_un name{};
	if (!fill_address(address, name)) {
		return nullptr;
	}
	auto impl = std::make_unique<Impl>();
	impl->descriptor = Descriptor(socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
	while (::connect(impl->descriptor.get(), reinterpret_cast<const sockaddr *>(&name), sizeof(name)) != 0) {
		// A full queue of clients gives EAGAIN, which no `poll` can wait for.
		if ((errno != EAGAIN && errno != EINTR) || Clock::now() >= deadline) {
			return nullptr;
		}
		usleep(10'000);
	}
	if (!is_same_user(impl->descriptor.get())) {
		return nullptr;
	}
	return std::unique_ptr<LocalClient>(new LocalClient(std::move(impl)));
}

bool LocalClient::send(std::string_view bytes, std::int64_t timeout_ms) {
	const Clock::time_point deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
	while (!bytes.empty()) {
		const ssize_t count = ::send(impl_->descriptor.get(), bytes.data(), bytes.size(), MSG_NOSIGNAL);
		if (count >= 0) {
			bytes.remove_prefix(static_cast<std::size_t>(count));
		} else if (errno == EAGAIN || errno == EWOULDBLOCK) {
			if (!impl_->wait(POLLOUT, deadline)) {
				return false;
			}
		} else if (errno != EINTR) {
			return false;
		}
	}
	return true;
}

LocalClient::Received LocalClient::receive(std::string &out, std::int64_t timeout_ms) {
	const Clock::time_point deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
	std::array<char, BUFFER_BYTES> buffer;
	for (;;) {
		const ssize_t count = recv(impl_->descriptor.get(), buffer.data(), buffer.size(), 0);
		if (count > 0) {
			out.append(buffer.data(), static_cast<std::size_t>(count));
			return Received::BYTES;
		}
		if (count == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
			return Received::CLOSED;
		}
		if (errno != EINTR && !impl_->wait(POLLIN, deadline)) {
			return Received::TIMED_OUT;
		}
	}
}

} // namespace gubbins::remote
