#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "pitwall/mcp_server.h"
#include "pitwall/wait_loops.h"

namespace gubbins::pitwall {

/// The scripts in the folder of the project. It keeps what it read, and reads a script again only when its file changed.
class ProjectScripts {
public:
	explicit ProjectScripts(std::string folder) : folder_(std::move(folder)) {}

	struct Loops {
		std::vector<WaitLoop> loops;
		/// The hash of the text of each script in `loops`, by its path.
		std::map<std::string, std::string> hashes;
		/// The files and folders that could not be read, so their loops are missing.
		std::int64_t unread = 0;
	};
	/// The loops that wait for `signals`. Nothing where the client no longer wants the answer. Several calls may ask at once.
	std::optional<Loops> loops(const FrameSignals &signals, const Interest &interest);

private:
	struct Script {
		std::uintmax_t size = 0;
		std::filesystem::file_time_type changed{};
		std::string hash;
		ScriptFacts facts;
	};
	bool read_all(const Interest &interest);

	const std::string folder_;
	std::mutex mutex_;
	/// By their res:// paths.
	std::map<std::string, Script> scripts_;
	/// Of the last reading.
	std::int64_t unread_ = 0;
};

} // namespace gubbins::pitwall
