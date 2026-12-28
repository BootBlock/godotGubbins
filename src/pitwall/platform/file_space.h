#pragma once

#include <cstdint>
#include <string>

namespace gubbins::pitwall {

/// Gives the space of the first `bytes` of a file back to the drive while another program writes at its end. They read as
/// zeros from then on, and nothing else of the file changes. Answers false where the drive cannot do that.
bool free_file_start(const std::string &path, std::uint64_t bytes);

} // namespace gubbins::pitwall
