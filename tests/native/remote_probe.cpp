// A client of the link for tools/remote_check.py, which runs a real game. It uses the same code as the pitwall program:
// the session file, the socket and the message form. Each command prints one line of JSON.
//   gubbins_remote_probe ask <process id> <request JSON> [<milliseconds>]   the reply to the request
//   gubbins_remote_probe file <process id>                                  the session file, its token as its length
//   gubbins_remote_probe threads <process id>                               its threads, and those that serve a link
// Exit code 0, or 2 for a wrong command, 3 for no session of that process, 4 for no connection, 5 for no reply.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>

#include "modules/remote/logic/json.h"
#include "modules/remote/logic/message.h"
#include "modules/remote/logic/session_file.h"
#include "modules/remote/platform/local_socket.h"
#include "modules/remote/platform/system.h"

#ifdef _WIN32
#include "core/platform/windows_text.h"

#include <tlhelp32.h>
#else
#include <filesystem>
#include <system_error>
#endif

using namespace gubbins::remote;
#ifdef _WIN32
using gubbins::narrow_of;
#endif

namespace {

using Clock = std::chrono::steady_clock;

constexpr const char *THREAD_NAME = "gubbins-remote";

std::optional<Session> session_of(std::int64_t process_id) {
	for (Session &session : list_sessions(private_subfolder(private_folder(), "sessions"))) {
		if (session.process_id == process_id) {
			return std::move(session);
		}
	}
	return std::nullopt;
}

struct Threads {
	int all = 0;
	int link = 0;
};

Threads count_threads(std::int64_t process_id) {
	Threads count;
#ifdef _WIN32
	const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
	THREADENTRY32 entry{};
	entry.dwSize = sizeof(entry);
	for (BOOL more = Thread32First(all, &entry); more != 0; more = Thread32Next(all, &entry)) {
		const HANDLE thread = entry.th32OwnerProcessID == static_cast<DWORD>(process_id)
				? OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ThreadID)
				: nullptr;
		wchar_t *name = nullptr;
		if (thread != nullptr && SUCCEEDED(GetThreadDescription(thread, &name))) {
			++count.all;
			count.link += narrow_of(name) == THREAD_NAME ? 1 : 0;
			LocalFree(name);
		}
		if (thread != nullptr) {
			CloseHandle(thread);
		}
	}
	CloseHandle(all);
#else
	std::error_code error;
	const std::string tasks = "/proc/" + std::to_string(process_id) + "/task";
	for (const auto &task : std::filesystem::directory_iterator(tasks, error)) {
		++count.all;
		count.link += read_file(task.path().string() + "/comm", 100) == std::string(THREAD_NAME) + "\n" ? 1 : 0;
	}
#endif
	return count;
}

/// Sends `json` and waits for the next message, until `deadline`.
std::optional<std::string> ask(LocalClient &client, MessageReader &reader, const std::string &json, Clock::time_point deadline) {
	const auto left = [deadline] {
		return std::max<std::int64_t>(0, std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count());
	};
	std::string message;
	if (!append_message(message, json) || !client.send(message, left())) {
		return std::nullopt;
	}
	while (reader.next() != ReadState::READY) {
		std::string bytes;
		if (client.receive(bytes, left()) != LocalClient::Received::BYTES) {
			return std::nullopt;
		}
		reader.add(bytes);
	}
	return std::string(reader.json());
}

int ask_game(const Session &session, const std::string &request, std::int64_t timeout_ms) {
	const Clock::time_point deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
	const std::unique_ptr<LocalClient> client = LocalClient::connect(session.address, timeout_ms);
	if (client == nullptr) {
		return 4;
	}
	MessageReader reader(OPEN_LIMITS);
	if (!ask(*client, reader, R"({"id":0,"call":"hello","token":")" + session.token + "\"}", deadline)) {
		return 5;
	}
	const std::optional<std::string> reply = ask(*client, reader, request, deadline);
	if (!reply.has_value()) {
		return 5;
	}
	std::puts(reply->c_str());
	return 0;
}

} // namespace

int main(int count, char **arguments) {
	const std::string command = count > 2 ? arguments[1] : "";
	const std::int64_t process_id = count > 2 ? std::atoll(arguments[2]) : 0;
	if (command == "threads") {
		const Threads threads = count_threads(process_id);
		std::printf("{\"all\":%d,\"link\":%d}\n", threads.all, threads.link);
		return 0;
	}
	if (command != "file" && (command != "ask" || count < 4)) {
		std::fputs("Usage: gubbins_remote_probe ask|file|threads <process id> [<request> [<milliseconds>]]\n", stderr);
		return 2;
	}
	std::optional<Session> session = session_of(process_id);
	if (!session.has_value()) {
		return 3;
	}
	if (command == "ask") {
		return ask_game(*session, arguments[3], count > 4 ? std::atoll(arguments[4]) : 20'000);
	}
	session->token = std::to_string(session->token.size());
	std::puts(session_text(*session).c_str());
	return 0;
}
