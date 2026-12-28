#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "core/logic/redactor.h"
#include "modules/remote/logic/log_ring.h"
#include "modules/remote/logic/session_file.h"
#include "pitwall/platform/file_space.h"

namespace gubbins::pitwall {

/// The most that is read of a log file: its end.
inline constexpr std::size_t MOST_LOG_BYTES = std::size_t{ 1 } << 20;

struct FileEnd {
	std::string text;
	/// The file had more before it.
	bool is_cut = false;
};
/// The last `most_bytes` of a file, from the start of a line, or nothing where it cannot be read. All of it is UTF-8.
std::optional<FileEnd> read_file_end(const std::string &path, std::size_t most_bytes);

/// Reads the text that the engine wrote to its log or its output, and adds the messages that `filter` takes to `ring`, as
/// the game's own listener would have given them. What the engine writes of a crash is one error.
///
/// Each passes `redactor` first, and the number of private values comes back. The file does not say where a printed message
/// ends, so all the output between two errors is one entry for the redactor, and one message a line for the reader.
std::int64_t read_log(std::string_view text, const remote::LogFilter &filter, remote::LogRing &ring, const logic::Redactor &redactor);

/// Frees the start of the file at `path`, all but its last `kept_bytes`, where more than `most_bytes` of it are left. The
/// game may write to it meanwhile, and nothing of that is lost. `cut` is the number of the freed bytes. On a drive that
/// cannot free a part of a file, the file is written anew with its end. Only a test gives another `free_start`.
void cut_output(const std::string &path, std::uint64_t most_bytes, std::size_t kept_bytes, std::uint64_t &cut,
		bool (*free_start)(const std::string &path, std::uint64_t bytes) = &free_file_start);

/// The text that is left of the game that ended: from `output`, the file that its output went to, or where that is empty or gone,
/// from the engine's log file. A later game of the project moves that file away, so the one that names the game is
/// searched beside it. Nothing where no file is left.
std::optional<FileEnd> ended_log(const remote::Session &session, const std::string &output);

} // namespace gubbins::pitwall
