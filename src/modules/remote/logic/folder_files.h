#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace gubbins::remote {

/// The paths of the files in `folder`.
std::vector<std::filesystem::path> files_in(const std::string &folder);
/// The seconds since the file was written, or 0 where that is not known.
std::int64_t age_s(const std::filesystem::path &path);

} // namespace gubbins::remote
