// Pins how the program starts another one. The regressions each catches: an argument that arrives changed, output that is
// lost or written over, a handle of this program that the new one keeps open, a program behind a launcher that is taken
// for ended or that stays after the end of all, and a later process that is ended in place of the one meant.
#include <doctest/doctest.h>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "child_program.h"
#include "core/machine_names.h"
#include "modules/remote/logic/path_text.h"
#include "modules/remote/platform/system.h"
#include "pitwall/log_file.h"
#include "pitwall/platform/child_process.h"
#include "remote_support.h"

#ifdef _WIN32
#include "core/platform/windows_text.h"
#else
#include <unistd.h>
#endif

using namespace gubbins::pitwall;
using namespace gubbins::remote;

namespace {

constexpr const char *VARIABLE = "GUBBINS_TEST_VALUE";

struct Folder {
	const std::string path = private_subfolder(test_folder(), test_name());
	~Folder() {
		std::error_code ignored;
		std::filesystem::remove_all(path_of(path), ignored);
	}
};

/// A start of this test program as `what`, with its output in `folder`.
ChildProcess::Start start_of(const Folder &folder, const std::string &what, const std::vector<std::string> &more = {}) {
	ChildProcess::Start start;
	std::error_code error;
	start.command = { text_of(std::filesystem::absolute(path_of(command_line().front()), error)), CHILD_ARGUMENT, what };
	start.command.insert(start.command.end(), more.begin(), more.end());
	start.folder = folder.path;
	start.output = folder.path + "/out.txt";
	return start;
}

std::string output_of(const Folder &folder) {
	return read_file_end(folder.path + "/out.txt", 100'000).value_or(FileEnd()).text;
}

} // namespace

/// `print <arguments>`: prints them, the variable and the folder, and gives 7. `behind`: starts `sleep` and is gone.
/// `tied` (Windows): as `behind`, but what it starts is tied to it.
/// `spin <file>`: reads the file, then keeps one core busy. `sleep`: prints its id, and runs until it is ended. `dots`: the same with a long line without an end. `handle <number>`: whether this process has that handle.
int gubbins::pitwall::run_as_child() {
	const std::vector<std::string> arguments = command_line();
	const std::string what = arguments.at(2);
	if (what == "print") {
		for (std::size_t index = 3; index < arguments.size(); ++index) {
			std::printf("<%s>\n", arguments[index].c_str());
		}
		std::printf("value %s\nfolder %s\n", gubbins::environment_value(VARIABLE).c_str(), text_of(std::filesystem::current_path().filename()).c_str());
		std::fflush(stdout);
		std::fprintf(stderr, "error output\n");
		return 7;
	}
	if (what == "spin") {
		const std::string text = read_file(arguments.at(3), std::size_t{ 1 } << 30).value_or("");
		std::printf("read %zu\n", text.size());
		std::fflush(stdout);
		for (const auto began = std::chrono::steady_clock::now(); std::chrono::steady_clock::now() - began < std::chrono::milliseconds(HUNG_MS);) {
		}
		return 0;
	}
#ifdef _WIN32
	if (what == "behind" || what == "tied") {
		ChildProcess::Start start;
		start.is_tied = what == "tied";
		start.command = { arguments.at(0), CHILD_ARGUMENT, "sleep" };
		start.folder = ".";
		start.output = arguments.at(3);
		std::string problem;
		return ChildProcess::start(start, problem) == nullptr ? 1 : 0;
	}
	if (what == "handle") {
		DWORD flags = 0;
		return GetHandleInformation(reinterpret_cast<HANDLE>(std::stoull(arguments.at(3))), &flags) != 0 ? 1 : 0;
	}
#else
	// As a script does it: what it starts stays in its group. `ChildProcess` would make a new one.
	if (what == "behind") {
		const pid_t later = fork();
		if (later != 0) {
			return later < 0 ? 1 : 0;
		}
	}
#endif
	if (what == "dots") {
		std::printf("%s", std::string(5'000, '.').c_str());
	} else {
		std::printf("id %lld\n", static_cast<long long>(own_process_id()));
	}
	std::fflush(stdout);
	std::this_thread::sleep_for(std::chrono::milliseconds(HUNG_MS));
	return 0;
}

TEST_CASE("a program gets its arguments, its variable and its folder, and its output goes to the end of the file") {
	const Folder folder;
	const std::vector<std::string> arguments = { "plain", "", "two words", "a\"quote", "slash\\", "two words\\", "\\\"", "a\\\"b c", "\xC3\x89t\xC3\xA9", "%PATH%", "$HOME" };
	ChildProcess::Start start = start_of(folder, "print", arguments);
	start.environment = { { VARIABLE, "\xC3\xA9 = 1" } };
	REQUIRE(write_private_file(start.output, "before\n"));
	std::string problem;
	const auto child = ChildProcess::start(start, problem);
	REQUIRE_MESSAGE(child != nullptr, problem);
	REQUIRE(comes_true([&] { return child->has_ended(); }));
	CHECK(child->exit_code() == 7);
	std::string text = output_of(folder);
	std::erase(text, '\r');
	std::string expected = "before\n";
	for (const std::string &argument : arguments) {
		expected += "<" + argument + ">\n";
	}
	CHECK(text == expected + "value \xC3\xA9 = 1\nfolder " + text_of(path_of(folder.path).filename()) + "\nerror output\n");
}

TEST_CASE("a program that is not there is refused with the reason") {
	const Folder folder;
	ChildProcess::Start start = start_of(folder, "print");
	start.command = { "gubbins-no-such-program" };
	std::string problem;
	CHECK(ChildProcess::start(start, problem) == nullptr);
	CHECK(problem == "The program to start was not found.");
#ifdef _WIN32
	start.command = { "tools/Start.CMD", "&calc" };
	CHECK(ChildProcess::start(start, problem) == nullptr);
	CHECK(problem.starts_with("A batch file"));
#endif
}

#ifdef _WIN32
// Windows refuses a Store program that is put into a job at its start, and lets what it starts leave the job.
TEST_CASE("a game behind the PowerShell of the Microsoft Store starts, and ends with all") {
	const Folder folder;
	const std::string shell = gubbins::environment_value("LOCALAPPDATA") + "/Microsoft/WindowsApps/pwsh.exe";
	std::error_code error;
	// The name is a link that only the start of a program can follow.
	if (!std::filesystem::exists(std::filesystem::symlink_status(path_of(shell), error))) {
		MESSAGE("not checked: this computer has no PowerShell of the Microsoft Store");
		return;
	}
	ChildProcess::Start start = start_of(folder, "sleep");
	const std::string own = start.command.front();
	start.command = { shell, "-NoProfile", "-Command", "& '" + own + "' " + CHILD_ARGUMENT + " sleep; exit $LASTEXITCODE" };
	std::string problem;
	const auto child = ChildProcess::start(start, problem);
	REQUIRE_MESSAGE(child != nullptr, problem);
	REQUIRE(comes_true([&] { return output_of(folder).find('\n') != std::string::npos; }));
	const std::int64_t id = std::stoll(output_of(folder).substr(3));
	CHECK_FALSE(child->has_ended());
	child->end_all();
	CHECK(comes_true([&] { return child->has_ended(); }));
	CHECK(comes_true([&] { return !process_start(id).has_value(); }));
}
#endif

TEST_CASE("the work of a program and of what it started is counted") {
	const Folder folder;
	const std::string file = folder.path + "/data.bin";
	constexpr std::size_t BYTES = 3'000'000;
	REQUIRE(write_private_file(file, std::string(BYTES, 'x')));
	std::string problem;
	const auto child = ChildProcess::start(start_of(folder, "spin", { file }), problem);
	REQUIRE_MESSAGE(child != nullptr, problem);
	CHECK(comes_true([&] { return child->work().read_bytes >= BYTES; }));
	CHECK(comes_true([&] { return child->work().processor >= std::chrono::milliseconds(200); }));
	child->end_all();
	CHECK(comes_true([&] { return child->has_ended(); }));
}

#ifdef _WIN32
TEST_CASE("a program that is tied to another one ends with it") {
	const Folder folder;
	std::string problem;
	const auto child = ChildProcess::start(start_of(folder, "tied", { folder.path + "/out.txt" }), problem);
	REQUIRE_MESSAGE(child != nullptr, problem);
	REQUIRE(comes_true([&] { return child->exit_code().has_value(); }));
	CHECK(child->exit_code() == 0);
	CHECK(comes_true([&] { return child->has_ended(); }));
}

TEST_CASE("a process that a launcher started out of sight is added, and then ends with all") {
	const Folder folder;
	const Folder other;
	std::string problem;
	const auto child = ChildProcess::start(start_of(folder, "sleep"), problem);
	const auto unseen = ChildProcess::start(start_of(other, "sleep"), problem);
	REQUIRE_MESSAGE((child != nullptr && unseen != nullptr), problem);
	REQUIRE(comes_true([&] { return output_of(other).find('\n') != std::string::npos; }));
	const std::int64_t id = std::stoll(output_of(other).substr(3));
	child->add(id, process_start(id).value_or(0));
	child->end_all();
	CHECK(comes_true([&] { return unseen->has_ended(); }));
}
#endif

TEST_CASE("a game behind a launcher that is gone still runs, and ends with all") {
	const Folder folder;
	std::string problem;
	const auto child = ChildProcess::start(start_of(folder, "behind", { folder.path + "/out.txt" }), problem);
	REQUIRE_MESSAGE(child != nullptr, problem);
	REQUIRE(comes_true([&] { return child->exit_code().has_value() && output_of(folder).find('\n') != std::string::npos; }));
	CHECK(child->exit_code() == 0);
	CHECK_FALSE(child->has_ended());
	const std::int64_t id = std::stoll(output_of(folder).substr(3));
	REQUIRE(process_start(id).has_value());
	child->end_all();
	CHECK(comes_true([&] { return child->has_ended(); }));
	// The system counts a process as gone a moment before it writes down its end.
	CHECK(comes_true([&] { return !process_start(id).has_value(); }));
}

#ifdef _WIN32
TEST_CASE("a process that is held gives its exit code after its end, and only the one that started then is held") {
	const Folder folder;
	std::string problem;
	const auto child = ChildProcess::start(start_of(folder, "sleep"), problem);
	REQUIRE_MESSAGE(child != nullptr, problem);
	REQUIRE(comes_true([&] { return output_of(folder).find('\n') != std::string::npos; }));
	const std::int64_t id = std::stoll(output_of(folder).substr(3));
	const std::uint64_t started = process_start(id).value_or(0);
	CHECK(HeldProcess::hold(id, started + 1) == nullptr);
	const auto held = HeldProcess::hold(id, started);
	REQUIRE(held != nullptr);
	CHECK_FALSE(held->exit_code().has_value());
	child->end_all();
	CHECK(comes_true([&] { return held->exit_code().has_value(); }));
	CHECK(held->exit_code() == 1);
}
#endif

TEST_CASE("only the process that started then is ended") {
	const Folder folder;
	std::string problem;
	const auto child = ChildProcess::start(start_of(folder, "sleep"), problem);
	REQUIRE_MESSAGE(child != nullptr, problem);
	REQUIRE(comes_true([&] { return output_of(folder).find('\n') != std::string::npos; }));
	const std::int64_t id = std::stoll(output_of(folder).substr(3));
	const std::uint64_t started = process_start(id).value_or(0);
	end_process(id, started + 1);
	std::this_thread::sleep_for(std::chrono::milliseconds(50));
	CHECK(process_start(id) == started);
	end_process(id, started);
	CHECK(comes_true([&] { return child->has_ended(); }));
}

#ifdef _WIN32
TEST_CASE("a program inherits no handle of this one but its output") {
	const Folder folder;
	SECURITY_ATTRIBUTES inheritable{ sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE };
	// Many, because the new program has handles of its own under some numbers.
	const HANDLE event = CreateEventW(&inheritable, TRUE, FALSE, nullptr);
	HANDLE far_one = nullptr;
	REQUIRE(event != nullptr);
	std::vector<HANDLE> all;
	for (int count = 0; count < 2'000; ++count) {
		DuplicateHandle(GetCurrentProcess(), event, GetCurrentProcess(), &far_one, 0, TRUE, DUPLICATE_SAME_ACCESS);
		all.push_back(far_one);
	}
	std::string problem;
	const auto child = ChildProcess::start(start_of(folder, "handle", { std::to_string(reinterpret_cast<std::uintptr_t>(far_one)) }), problem);
	REQUIRE_MESSAGE(child != nullptr, problem);
	REQUIRE(comes_true([&] { return child->has_ended(); }));
	CHECK(child->exit_code() == 0);
	for (const HANDLE one : all) {
		CloseHandle(one);
	}
	CloseHandle(event);
}
#endif
