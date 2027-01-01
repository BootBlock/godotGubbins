#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace gubbins::remote {

/// A connection of a `LocalSocket`. A number is never used again, so one that is gone names nothing.
using ConnectionId = std::uint64_t;

/// What a `LocalSocket` tells its owner, on the thread that waits, from inside `wait`.
class SocketEvents {
public:
	virtual ~SocketEvents() = default;
	virtual void on_open(ConnectionId connection) = 0;
	/// Bytes that came, which end with the call.
	virtual void on_bytes(ConnectionId connection, std::string_view bytes) = 0;
	/// The connection is gone, whichever end closed it. Nothing more is told of it.
	virtual void on_closed(ConnectionId connection) = 0;
};

/// The carrier of the remote link in the game: a named pipe on Windows, a Unix socket on Linux. Neither has a network
/// address, so no web page and no other machine can reach it, and only the user that runs the game may open it. A
/// carrier that a web page could reach (HTTP, a WebSocket) must also check the origin of each connection: this one has
/// none to check.
///
/// One thread owns it, waits in it and sends through it. That thread sleeps in the operating system while nothing comes.
/// Only `wake` may be called from another thread.
class LocalSocket {
public:
	static constexpr std::size_t MOST_CONNECTIONS = 8;
	/// The most bytes that may wait for a reader, and the longest that a reader may take none of them, before its
	/// connection closes.
	static constexpr std::size_t MOST_WAITING_BYTES = std::size_t{ 40 } << 20;
	static constexpr std::int64_t STALLED_MS = 10'000;
	/// How long a connection that `close` ends stays, for its reader to take the last bytes.
	static constexpr std::int64_t CLOSING_MS = 1'000;

	/// Opens a socket at `address` (`socket_address`), which nothing may use yet. Null where that fails, with the reason in
	/// `problem`. Only a test gives another `stalled_ms`.
	static std::unique_ptr<LocalSocket> listen(
			const std::string &address, std::string &problem, std::int64_t stalled_ms = STALLED_MS);
	~LocalSocket();
	LocalSocket(const LocalSocket &) = delete;
	LocalSocket &operator=(const LocalSocket &) = delete;

	/// Sleeps until something comes, `wake` is called or `timeout_ms` is over (below 0: no limit), and tells `events` all
	/// that came.
	void wait(std::int64_t timeout_ms, SocketEvents &events);
	/// Sends `bytes`, now or as the reader takes them. A connection that is gone takes none.
	void send(ConnectionId connection, std::string bytes);
	/// Ends the connection once its waiting bytes are read. Nothing more is read from it.
	void close(ConnectionId connection);
	/// Ends the `wait` under way, or the next one. From any thread.
	void wake() noexcept;

private:
	struct Impl;
	explicit LocalSocket(std::unique_ptr<Impl> impl);
	std::unique_ptr<Impl> impl_;
};

/// The other end of the link: the pitwall program's and the tests'. Each call waits at most its time limit.
class LocalClient {
public:
	enum class Received : std::uint8_t {
		BYTES,
		TIMED_OUT,
		CLOSED,
	};

	/// Null where nothing that the same user runs listens at `address`, or it takes no more connections until the limit.
	static std::unique_ptr<LocalClient> connect(const std::string &address, std::int64_t timeout_ms);
	~LocalClient();
	LocalClient(const LocalClient &) = delete;
	LocalClient &operator=(const LocalClient &) = delete;

	/// Whether all of `bytes` went out. After a false the connection is of no more use.
	bool send(std::string_view bytes, std::int64_t timeout_ms);
	/// Adds what came to the end of `out`.
	Received receive(std::string &out, std::int64_t timeout_ms);

private:
	struct Impl;
	explicit LocalClient(std::unique_ptr<Impl> impl);
	std::unique_ptr<Impl> impl_;
};

} // namespace gubbins::remote
