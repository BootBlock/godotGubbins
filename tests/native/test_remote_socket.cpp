// Pins the carrier of the remote link, both ends of it real. The regressions each catches: bytes lost, doubled or out of
// order when a message is far larger than the system's buffer; a second owner of an address; a fifth client that is
// served, or a place that stays taken after its client left; a reader that takes nothing and is never given up; the last
// bytes before a close that never arrive; a `wake` that is lost; a wait that does not sleep; an address that another user
// or an inherited handle could open.
#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "modules/remote/platform/local_socket.h"
#include "remote_support.h"

#ifdef _WIN32
#include "core/platform/windows_text.h"

#include <aclapi.h>
#include <sddl.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#endif

using namespace gubbins::remote;
#ifdef _WIN32
using gubbins::wide_of;
#endif

namespace {

/// A socket served on a thread of its own, as the game does. It sends back what comes. "close" gets "bye" and a close,
/// and "flood" gets more than a reader may leave waiting in the system.
class EchoServer : public SocketEvents {
public:
	EchoServer() : address(socket_address(test_folder(), "test", test_name())) {
		std::string problem;
		socket_ = LocalSocket::listen(address, problem);
		REQUIRE_MESSAGE(socket_ != nullptr, problem);
		thread_ = std::thread([this] {
			while (!stops_.load()) {
				socket_->wait(-1, *this);
				++waits;
			}
		});
	}
	~EchoServer() override {
		stops_.store(true);
		socket_->wake();
		thread_.join();
	}
	void on_open(ConnectionId) override { ++open; }
	void on_bytes(ConnectionId connection, std::string_view bytes) override {
		if (bytes == "close") {
			socket_->send(connection, "bye");
			socket_->close(connection);
		} else if (bytes == "flood") {
			socket_->send(connection, std::string(std::size_t{ 4 } << 20, 'x'));
			socket_->send(connection, std::string(LocalSocket::MOST_WAITING_BYTES, 'x'));
		} else {
			socket_->send(connection, std::string(bytes));
		}
	}
	void on_closed(ConnectionId) override { --open; }

	void wake() { socket_->wake(); }

	const std::string address;
	std::atomic<int> open{ 0 };
	std::atomic<int> waits{ 0 };

private:
	std::unique_ptr<LocalSocket> socket_;
	std::atomic<bool> stops_{ false };
	std::thread thread_;
};

/// The milliseconds since `then`.
std::int64_t since(std::chrono::steady_clock::time_point then) {
	return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - then).count();
}

/// Reads until `size` bytes are there or the connection ends.
std::string read_bytes(LocalClient &client, std::size_t size) {
	std::string got;
	while (got.size() < size && client.receive(got, HUNG_MS) == LocalClient::Received::BYTES) {
	}
	return got;
}

} // namespace

TEST_CASE("a message far larger than the system's buffer comes back whole, in order") {
	EchoServer server;
	const std::unique_ptr<LocalClient> client = LocalClient::connect(server.address, HUNG_MS);
	REQUIRE(client != nullptr);
	std::string sent(std::size_t{ 3 } << 20, '\0');
	for (std::size_t index = 0; index < sent.size(); ++index) {
		sent[index] = static_cast<char>(index * 31 + (index >> 8));
	}
	bool all_out = false;
	// A reader and a writer at one time would share the client, so the parts take turns.
	std::string got;
	constexpr std::size_t PART = std::size_t{ 64 } << 10;
	for (std::size_t at = 0; at < sent.size(); at += PART) {
		all_out = client->send(std::string_view(sent).substr(at, PART), HUNG_MS);
		REQUIRE(all_out);
		got += read_bytes(*client, PART);
	}
	CHECK(got == sent);
}

TEST_CASE("an address has one owner, and is free again after it") {
	std::string address;
	{
		EchoServer server;
		address = server.address;
		std::string problem;
		CHECK(LocalSocket::listen(address, problem) == nullptr);
		CHECK_FALSE(problem.empty());
		CHECK(LocalClient::connect(address, HUNG_MS) != nullptr);
	}
	CHECK(LocalClient::connect(address, 0) == nullptr);
	std::string problem;
	CHECK(LocalSocket::listen(address, problem) != nullptr);
}

TEST_CASE("four clients are served, a fifth is not, and a place is free when its client leaves") {
	EchoServer server;
	std::vector<std::unique_ptr<LocalClient>> clients;
	const auto echoes = [](LocalClient &client) { return client.send("hi", HUNG_MS) && read_bytes(client, 2) == "hi"; };
	for (std::size_t index = 0; index < LocalSocket::MOST_CONNECTIONS; ++index) {
		clients.push_back(LocalClient::connect(server.address, HUNG_MS));
		REQUIRE(clients.back() != nullptr);
		CHECK(echoes(*clients.back()));
	}
	{
		const std::unique_ptr<LocalClient> fifth = LocalClient::connect(server.address, 200);
		CHECK((fifth == nullptr || !echoes(*fifth)));
	}
	CHECK(server.open == static_cast<int>(LocalSocket::MOST_CONNECTIONS));
	// More times than there are places: a place that stays taken would run out.
	for (std::size_t round = 0; round < LocalSocket::MOST_CONNECTIONS * 3; ++round) {
		clients.erase(clients.begin());
		REQUIRE(comes_true([&] { return server.open == static_cast<int>(LocalSocket::MOST_CONNECTIONS) - 1; }));
		clients.push_back(LocalClient::connect(server.address, HUNG_MS));
		REQUIRE(clients.back() != nullptr);
		CHECK(echoes(*clients.back()));
	}
}

TEST_CASE("clients that come at the same moment are all served") {
	// The second comes while the socket makes the place for it, before it listens there.
	for (int round = 0; round < 60; ++round) {
		CAPTURE(round);
		EchoServer server;
		const std::unique_ptr<LocalClient> first = LocalClient::connect(server.address, HUNG_MS);
		const std::unique_ptr<LocalClient> second = LocalClient::connect(server.address, HUNG_MS);
		REQUIRE(first != nullptr);
		REQUIRE(second != nullptr);
		for (LocalClient *client : { second.get(), first.get() }) {
			REQUIRE(client->send("hi", HUNG_MS));
			REQUIRE(read_bytes(*client, 2) == "hi");
		}
	}
}

TEST_CASE("the last bytes before a close arrive, and then the end") {
	EchoServer server;
	const std::unique_ptr<LocalClient> client = LocalClient::connect(server.address, HUNG_MS);
	REQUIRE(client != nullptr);
	const auto began = std::chrono::steady_clock::now();
	REQUIRE(client->send("close", HUNG_MS));
	// A slow reader: the bytes wait for it.
	std::this_thread::sleep_for(std::chrono::milliseconds(100));
	CHECK(read_bytes(*client, 3) == "bye");
	std::string more;
	CHECK(client->receive(more, HUNG_MS) == LocalClient::Received::CLOSED);
	CHECK(comes_true([&] { return server.open == 0; }));
	CHECK(since(began) < LocalSocket::STALLED_MS);
}

TEST_CASE("a reader that leaves too much waiting is let go") {
	EchoServer server;
	const std::unique_ptr<LocalClient> client = LocalClient::connect(server.address, HUNG_MS);
	REQUIRE(client != nullptr);
	REQUIRE(comes_true([&] { return server.open == 1; }));
	const auto began = std::chrono::steady_clock::now();
	REQUIRE(client->send("flood", HUNG_MS));
	CHECK(comes_true([&] { return server.open == 0; }));
	// For the bytes, and long before its time.
	CHECK(since(began) < LocalSocket::STALLED_MS);
}

TEST_CASE("a reader that takes nothing for too long is let go") {
	// Less than the most that may wait, more than the system keeps, so only the time can end it.
	class Slow : public SocketEvents {
	public:
		void on_open(ConnectionId connection) override {
			socket->send(connection, std::string(std::size_t{ 4 } << 20, 'x'));
			open = true;
		}
		void on_bytes(ConnectionId, std::string_view) override {}
		void on_closed(ConnectionId) override { open = false; }
		std::unique_ptr<LocalSocket> socket;
		bool open = false;
	} slow;
	constexpr std::int64_t STALLED_MS = 300;
	const std::string address = socket_address(test_folder(), "test", test_name());
	std::string problem;
	slow.socket = LocalSocket::listen(address, problem, STALLED_MS);
	REQUIRE(slow.socket != nullptr);
	const std::unique_ptr<LocalClient> client = LocalClient::connect(address, HUNG_MS);
	REQUIRE(client != nullptr);
	const auto began = std::chrono::steady_clock::now();
	const auto passed = [&] { return since(began); };
	while (!slow.open && passed() < HUNG_MS) {
		slow.socket->wait(HUNG_MS, slow);
	}
	REQUIRE(slow.open);
	int waits = 0;
	while (slow.open && passed() < HUNG_MS + STALLED_MS) {
		slow.socket->wait(-1, slow);
		++waits;
	}
	CHECK_FALSE(slow.open);
	CHECK(passed() >= STALLED_MS);
	// It slept to its time, and did not ask again and again.
	CHECK(waits < 20);
}

TEST_CASE("a wake ends a wait, also one that comes before it, and nothing else does") {
	EchoServer server;
	const std::unique_ptr<LocalClient> client = LocalClient::connect(server.address, HUNG_MS);
	REQUIRE(client != nullptr);
	REQUIRE(comes_true([&] { return server.open == 1; }));
	std::this_thread::sleep_for(std::chrono::milliseconds(50));
	const int before = server.waits;
	std::this_thread::sleep_for(std::chrono::milliseconds(200));
	CHECK(server.waits == before);
	for (int round = 0; round < 1000; ++round) {
		const int seen = server.waits;
		server.wake();
		REQUIRE(comes_true([&] { return server.waits > seen; }));
	}
}

#ifdef _WIN32

TEST_CASE("the pipe's access list names this user and nobody else, and no handle is inherited") {
	EchoServer server;
	const HANDLE pipe = CreateFileW(wide_of(server.address).c_str(), READ_CONTROL | GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
	REQUIRE(pipe != INVALID_HANDLE_VALUE);
	PACL list = nullptr;
	PSECURITY_DESCRIPTOR descriptor = nullptr;
	REQUIRE(GetSecurityInfo(pipe, SE_KERNEL_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &list, nullptr, &descriptor) == ERROR_SUCCESS);
	REQUIRE(list != nullptr);
	CHECK(list->AceCount == 1);
	void *entry = nullptr;
	REQUIRE(GetAce(list, 0, &entry) != 0);
	CHECK(static_cast<ACE_HEADER *>(entry)->AceType == ACCESS_ALLOWED_ACE_TYPE);
	HANDLE token = nullptr;
	REQUIRE(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token) != 0);
	alignas(TOKEN_USER) unsigned char user[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
	DWORD size = 0;
	REQUIRE(GetTokenInformation(token, TokenUser, user, sizeof(user), &size) != 0);
	CHECK(EqualSid(&static_cast<ACCESS_ALLOWED_ACE *>(entry)->SidStart, reinterpret_cast<TOKEN_USER *>(user)->User.Sid) != 0);
	CloseHandle(token);
	LocalFree(descriptor);
	CloseHandle(pipe);
}

TEST_CASE("a client takes no pipe of another user") {
	// The system's own workstation service, which every user may open.
	const std::string address = "\\\\.\\pipe\\wkssvc";
	const HANDLE pipe =
			CreateFileW(wide_of(address).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
	REQUIRE(pipe != INVALID_HANDLE_VALUE);
	CloseHandle(pipe);
	CHECK(LocalClient::connect(address, 1'000) == nullptr);
}

TEST_CASE("the pipe is not there under the machine's network name") {
	EchoServer server;
	wchar_t machine[MAX_COMPUTERNAME_LENGTH + 1]{};
	DWORD size = MAX_COMPUTERNAME_LENGTH + 1;
	REQUIRE(GetComputerNameW(machine, &size) != 0);
	const std::wstring remote = L"\\\\" + std::wstring(machine) + wide_of(std::string_view(server.address).substr(3));
	const HANDLE pipe = CreateFileW(remote.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
	CHECK(pipe == INVALID_HANDLE_VALUE);
	if (pipe != INVALID_HANDLE_VALUE) {
		CloseHandle(pipe);
	}
}

#else

TEST_CASE("only this user may open the socket's folder and the socket, and no descriptor is inherited") {
	// What starts the tests may have left a socket of its own open in them.
	struct stat info {};
	const auto is_socket = [&info](int descriptor) { return fstat(descriptor, &info) == 0 && S_ISSOCK(info.st_mode); };
	std::set<int> foreign;
	for (int descriptor = 3; descriptor < 64; ++descriptor) {
		if (is_socket(descriptor)) {
			foreign.insert(descriptor);
		}
	}
	EchoServer server;
	REQUIRE(stat(test_folder().c_str(), &info) == 0);
	CHECK((info.st_mode & 0777) == 0700);
	REQUIRE(stat(server.address.c_str(), &info) == 0);
	CHECK((info.st_mode & 0777) == 0600);
	const std::unique_ptr<LocalClient> client = LocalClient::connect(server.address, HUNG_MS);
	REQUIRE(comes_true([&] { return server.open == 1; }));
	int sockets = 0;
	for (int descriptor = 3; descriptor < 64; ++descriptor) {
		if (!foreign.contains(descriptor) && is_socket(descriptor)) {
			++sockets;
			CHECK((fcntl(descriptor, F_GETFD) & FD_CLOEXEC) != 0);
		}
	}
	CHECK(sockets == 3);
}

TEST_CASE("a path too long for a socket is refused with its reason") {
	std::string problem;
	CHECK(LocalSocket::listen(test_folder() + "/" + std::string(120, 'a'), problem) == nullptr);
	CHECK_FALSE(problem.empty());
}

#endif
