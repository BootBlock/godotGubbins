#include "modules/remote/logic/folder_files.h"

#include <chrono>
#include <system_error>

#include "modules/remote/logic/path_text.h"

namespace gubbins::remote {

std::vector<std::filesystem::path> files_in(const std::string &folder) {
	std::vector<std::filesystem::path> files;
	std::error_code error;
	std::filesystem::directory_iterator entry(path_of(folder), error);
	for (; !error && entry != std::filesystem::directory_iterator(); entry.increment(error)) {
		files.push_back(entry->path());
	}
	return files;
}

std::int64_t age_s(const std::filesystem::path &path) {
	std::error_code error;
	const std::filesystem::file_time_type changed = std::filesystem::last_write_time(path, error);
	if (error) {
		return 0;
	}
	return std::chrono::duration_cast<std::chrono::seconds>(std::filesystem::file_time_type::clock::now() - changed).count();
}

} // namespace gubbins::remote
