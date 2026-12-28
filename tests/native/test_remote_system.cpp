// Pins what the remote link asks of the operating system. The regressions each catches: a token that is not random; a
// session file cut in half, left as a draft or open to others; a path with letters outside ASCII lost; a process id that
// a later process has, taken for the game.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <string>

#include "modules/remote/platform/system.h"
#include "remote_support.h"

#ifndef _WIN32
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace gubbins::remote;

TEST_CASE("random bytes differ each time and fill the whole token") {
	TokenBytes first{};
	TokenBytes second{};
	TokenBytes all{};
	REQUIRE(random_bytes(first));
	REQUIRE(random_bytes(second));
	CHECK(first != second);
	// A byte that is never filled stays 0 through every round.
	for (int round = 0; round < 32; ++round) {
		REQUIRE(random_bytes(first));
		for (std::size_t index = 0; index < all.size(); ++index) {
			all[index] = static_cast<unsigned char>(all[index] | first[index]);
		}
	}
	for (const unsigned char byte : all) {
		CHECK(byte != 0);
	}
}

TEST_CASE("a private file is written whole, replaced whole, and read back") {
	const std::string folder = private_subfolder(test_folder(), test_name() + "-\xC3\xA9");
	REQUIRE_FALSE(folder.empty());
	const std::string path = folder + "/file.json";
	REQUIRE(write_private_file(path, "a longer first text"));
	REQUIRE(write_private_file(path, "second\n"));
	CHECK(read_file(path, 100) == "second\n");
	// No draft stays beside it.
	const std::filesystem::path written(std::u8string(folder.begin(), folder.end()));
	CHECK(std::distance(std::filesystem::directory_iterator(written), std::filesystem::directory_iterator()) == 1);
	CHECK(read_file(path, 7) == "second\n");
	CHECK_FALSE(read_file(path, 6).has_value());
	CHECK_FALSE(read_file(folder + "/none", 100).has_value());
	CHECK_FALSE(write_private_file(folder + "/none/file.json", "x"));
#ifndef _WIN32
	struct stat info {};
	REQUIRE(stat(path.c_str(), &info) == 0);
	CHECK((info.st_mode & 0777) == 0600);
	REQUIRE(chmod(folder.c_str(), 0750) == 0);
	CHECK(private_subfolder(test_folder(), folder.substr(folder.rfind('/') + 1)).empty());
#endif
}

TEST_CASE("the command line starts with this program and has each argument") {
	const std::vector<std::string> arguments = command_line();
	REQUIRE_FALSE(arguments.empty());
	CHECK(arguments[0].find("gubbins_native_tests") != std::string::npos);
	// CTest gives this argument, and doctest read it from the arguments of `main`.
	const bool given = std::find(arguments.begin(), arguments.end(), "--no-intro") != arguments.end();
	CHECK(given == doctest::getContextOptions()->no_intro);
}

TEST_CASE("the start of a process is a fixed number, and a process that is gone has none") {
	const auto own = process_start(own_process_id());
	REQUIRE(own.has_value());
	CHECK(*own != 0);
	CHECK(process_start(own_process_id()) == own);
	CHECK_FALSE(process_start(0x7FFFFFFC).has_value());
#ifndef _WIN32
	const pid_t child = fork();
	if (child == 0) {
		pause();
		_exit(0);
	}
	CHECK(process_start(child).has_value());
	kill(child, SIGKILL);
	siginfo_t gone{};
	REQUIRE(waitid(P_PID, static_cast<id_t>(child), &gone, WEXITED | WNOWAIT) == 0);
	// Ended, and not collected yet by its parent.
	CHECK_FALSE(process_start(child).has_value());
	waitpid(child, nullptr, 0);
#endif
}

#ifndef _WIN32
TEST_CASE("a program that was started with few variables finds the same private folder") {
	const char *named = std::getenv("XDG_RUNTIME_DIR");
	const std::string before = named == nullptr ? "" : named;
	const std::string usual = "/run/user/" + std::to_string(geteuid());
	unsetenv("XDG_RUNTIME_DIR");
	const std::string without = private_folder();
	setenv("XDG_RUNTIME_DIR", usual.c_str(), 1);
	const std::string with = private_folder();
	// As `su` leaves it: the folder of another user, or one that is not there.
	setenv("XDG_RUNTIME_DIR", "/none", 1);
	const std::string with_wrong = private_folder();
	if (named == nullptr) {
		unsetenv("XDG_RUNTIME_DIR");
	} else {
		setenv("XDG_RUNTIME_DIR", before.c_str(), 1);
	}
	CHECK_FALSE(without.empty());
	CHECK(without == with);
	CHECK(without == with_wrong);
}
#endif
