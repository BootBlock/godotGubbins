// A platform with no carrier yet: no link opens, and the reason says why.
#include "modules/remote/platform/local_socket.h"
#include "modules/remote/platform/system.h"

namespace gubbins::remote {

struct LocalSocket::Impl {};
LocalSocket::LocalSocket(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
LocalSocket::~LocalSocket() = default;
std::unique_ptr<LocalSocket> LocalSocket::listen(
		const std::string & /*address*/, std::string &problem, std::int64_t /*stalled_ms*/) {
	problem = "This platform has no link yet.";
	return nullptr;
}
void LocalSocket::wait(std::int64_t /*timeout_ms*/, SocketEvents & /*events*/) {}
void LocalSocket::send(ConnectionId /*connection*/, std::string /*bytes*/) {}
void LocalSocket::close(ConnectionId /*connection*/) {}
void LocalSocket::wake() noexcept {}

struct LocalClient::Impl {};
LocalClient::LocalClient(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
LocalClient::~LocalClient() = default;
std::unique_ptr<LocalClient> LocalClient::connect(const std::string & /*address*/, std::int64_t /*timeout_ms*/) {
	return nullptr;
}
bool LocalClient::send(std::string_view /*bytes*/, std::int64_t /*timeout_ms*/) {
	return false;
}
LocalClient::Received LocalClient::receive(std::string & /*out*/, std::int64_t /*timeout_ms*/) {
	return Received::CLOSED;
}

bool random_bytes(TokenBytes & /*bytes*/) {
	return false;
}
std::string private_folder() {
	return {};
}
std::string private_subfolder(const std::string & /*folder*/, std::string_view /*name*/) {
	return {};
}
std::string socket_address(const std::string & /*folder*/, std::string_view /*id*/, std::string_view /*random*/) {
	return {};
}
void remove_dead_socket(const std::string & /*folder*/, const std::string & /*address*/) {}
bool write_private_file(const std::string & /*path*/, std::string_view /*text*/) {
	return false;
}
std::optional<std::string> read_file(const std::string & /*path*/, std::size_t /*most_bytes*/) {
	return std::nullopt;
}
std::vector<std::string> command_line() {
	return {};
}
void end_own_process() {}

std::int64_t own_process_id() {
	return 0;
}
std::optional<std::uint64_t> process_start(std::int64_t /*id*/) {
	return std::nullopt;
}
std::optional<std::vector<SystemDialog>> system_dialogs() {
	return std::nullopt;
}
void name_this_thread(const char * /*name*/) {}

} // namespace gubbins::remote
