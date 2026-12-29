// Pins the files that keep the records of ended games. The regressions each catches: a record that comes back changed, one
// that stays after its game began another, files that grow without an end, the newest file removed and not the oldest, and
// a file of another version that is read as numbers.
#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <string>
#include <system_error>

#include "modules/remote/logic/kept_runs.h"
#include "modules/remote/logic/path_text.h"
#include "modules/remote/logic/session_file.h"
#include "modules/remote/platform/system.h"
#include "remote_support.h"

using namespace gubbins::remote;

namespace {

struct Folder {
	const std::string path = private_subfolder(test_folder(), test_name());
	~Folder() {
		std::error_code ignored;
		std::filesystem::remove_all(path_of(path), ignored);
	}
	std::filesystem::path file(const std::string &id) const { return path_of(path + "/" + id + ".run"); }
	void make_older(const std::string &id, std::int64_t seconds) const {
		std::filesystem::last_write_time(file(id), std::filesystem::file_time_type::clock::now() - std::chrono::seconds(seconds));
	}
};

ValueRecord sample(double speed) {
	ValueRecord record({ { "Boat", "speed" } }, 1);
	record.begin_step(7);
	record.set(0, { ValueKind::NUMBER, { speed } });
	return record;
}

} // namespace

TEST_CASE("the record of a game is there until the game begins another one") {
	const Folder folder;
	CHECK_FALSE(kept_run(folder.path, "boat-0001").has_value());
	REQUIRE(keep_run(folder.path, "boat-0001", sample(1.0)));
	REQUIRE(keep_run(folder.path, "boat-0001", sample(2.5)));
	const std::optional<RecordedRun> run = kept_run(folder.path, "boat-0001");
	REQUIRE(run.has_value());
	CHECK(run->reading(1, 0).parts[0] == 2.5);
	CHECK(run->first_frame == 7);
	forget_run(folder.path, "boat-0001");
	CHECK_FALSE(kept_run(folder.path, "boat-0001").has_value());
}

TEST_CASE("old records go, and then the oldest above the limit") {
	const Folder folder;
	for (const char *id : { "a", "b", "c", "d" }) {
		REQUIRE(keep_run(folder.path, id, sample(1.0)));
	}
	const std::uint64_t one = std::filesystem::file_size(folder.file("a"));
	folder.make_older("a", 30);
	folder.make_older("b", KEEP_ENDED_S + 60);
	folder.make_older("c", 20);
	folder.make_older("d", 10);
	tidy_runs(folder.path);
	CHECK(kept_run(folder.path, "a").has_value());
	CHECK_FALSE(kept_run(folder.path, "b").has_value());
	REQUIRE(keep_run(folder.path, "e", sample(1.0), 3 * one));
	CHECK_FALSE(kept_run(folder.path, "a").has_value());
	for (const char *id : { "c", "d", "e" }) {
		CHECK_MESSAGE(kept_run(folder.path, id).has_value(), id);
	}
}

TEST_CASE("a file that is no such record gives nothing") {
	const Folder folder;
	REQUIRE(keep_run(folder.path, "boat-0001", sample(1.0)));
	const std::string path = folder.path + "/boat-0001.run";
	std::string bytes = read_file(path, MOST_KEPT_BYTES).value();
	// The first bytes name the version of the layout.
	++bytes.front();
	REQUIRE(write_private_file(path, bytes));
	CHECK_FALSE(kept_run(folder.path, "boat-0001").has_value());
	--bytes.front();
	REQUIRE(write_private_file(path, bytes));
	CHECK(kept_run(folder.path, "boat-0001").has_value());
}
