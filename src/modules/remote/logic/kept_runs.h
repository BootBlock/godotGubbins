#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "modules/remote/logic/recorded_run.h"

namespace gubbins::remote {

// The finished record of each game as a file, so that a later game can be compared with one that ended. The folder is one
// that only the user may read (`private_subfolder`). A file stays as long as the log of an ended game (`KEEP_ENDED_S`).

/// What the files of a folder take at most. The largest record takes 4.5 MB.
inline constexpr std::uint64_t MOST_KEPT_BYTES = std::uint64_t{ 64 } << 20;

/// Writes the record of the game `id` in place of its last one, and removes the oldest files above `most_bytes`.
bool keep_run(const std::string &folder, const std::string &id, const ValueRecord &record, std::uint64_t most_bytes = MOST_KEPT_BYTES);
/// Removes the record of the game `id`, because the game begins another one.
void forget_run(const std::string &folder, const std::string &id);
/// The record of the game `id`, or nothing where none is left or this program cannot read it.
std::optional<RecordedRun> kept_run(const std::string &folder, const std::string &id);
/// Removes the files that are too old, and then the oldest ones above `most_bytes`.
void tidy_runs(const std::string &folder, std::uint64_t most_bytes = MOST_KEPT_BYTES);

} // namespace gubbins::remote
