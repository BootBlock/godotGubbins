#include "modules/remote/logic/kept_runs.h"

#include <algorithm>
#include <filesystem>
#include <system_error>
#include <vector>

#include "modules/remote/logic/folder_files.h"
#include "modules/remote/logic/message.h"
#include "modules/remote/logic/path_text.h"
#include "modules/remote/logic/session_file.h"
#include "modules/remote/platform/system.h"

namespace gubbins::remote {

namespace {

std::string file_of(const std::string &folder, const std::string &id) {
	return folder + "/" + id + ".run";
}

} // namespace

bool keep_run(const std::string &folder, const std::string &id, const ValueRecord &record, std::uint64_t most_bytes) {
	const bool is_kept = write_private_file(file_of(folder, id), packed_run(record));
	tidy_runs(folder, most_bytes);
	return is_kept;
}

void forget_run(const std::string &folder, const std::string &id) {
	std::error_code ignored;
	std::filesystem::remove(path_of(file_of(folder, id)), ignored);
}

std::optional<RecordedRun> kept_run(const std::string &folder, const std::string &id) {
	const std::optional<std::string> bytes = read_file(file_of(folder, id), OPEN_LIMITS.block_bytes);
	return bytes.has_value() ? unpacked_run(*bytes) : std::nullopt;
}

void tidy_runs(const std::string &folder, std::uint64_t most_bytes) {
	struct Kept {
		std::filesystem::path path;
		std::filesystem::file_time_type written;
		std::uint64_t bytes = 0;
	};
	std::vector<Kept> kept;
	for (const std::filesystem::path &path : files_in(folder)) {
		std::error_code error;
		// A draft that a game writes now is among them.
		if (age_s(path) > KEEP_ENDED_S) {
			std::filesystem::remove(path, error);
			continue;
		}
		const std::filesystem::file_time_type written = std::filesystem::last_write_time(path, error);
		const std::uint64_t bytes = error ? 0 : std::filesystem::file_size(path, error);
		if (!error) {
			kept.push_back({ path, written, bytes });
		}
	}
	std::sort(kept.begin(), kept.end(), [](const Kept &left, const Kept &right) { return left.written > right.written; });
	std::uint64_t all = 0;
	for (const Kept &one : kept) {
		all += one.bytes;
		if (all > most_bytes) {
			std::error_code ignored;
			std::filesystem::remove(one.path, ignored);
		}
	}
}

} // namespace gubbins::remote
