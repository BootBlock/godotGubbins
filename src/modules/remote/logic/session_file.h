#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gubbins::remote {

/// What a watch of an agent said of the whole run of a game, as the game ended.
struct RunVerdict {
	/// The name that the agent's program gave the game.
	std::string client;
	/// The name of the watch.
	std::string watch;
	std::string text;
};

/// What a game with an open link writes for the program that looks for it. The file is in a folder that only the user
/// may read, because it has the token.
struct Session {
	/// The name of the session, short and readable: "harbour-4f2a". Also the name of its file.
	std::string id;
	std::int64_t process_id = 0;
	/// When the process started (`process_start`), so a later process with the same id is not taken for the game.
	std::uint64_t process_start = 0;
	std::string address;
	/// Empty once the game ended.
	std::string token;
	/// The project's folder, or empty for an exported game, which does not know it.
	std::string project;
	/// The project's name.
	std::string name;
	/// What the game was started with: a scene or a script.
	std::string scene;
	/// The version of the library.
	std::string version;
	/// The file that the engine writes its log to, or empty where it writes none.
	std::string log_file;
	/// The folder that the project calls `user://`, for the redactor of a log that the pitwall program reads itself.
	std::string user_folder;
	/// The one-time value that the program which started the game gave it, or empty. It opens nothing.
	std::string starter;
	/// Seconds since 1970: when the link opened, and when the game ended (0 while it runs).
	std::int64_t opened = 0;
	std::int64_t ended = 0;
	/// Written as the game ends. A game that crashed, or was ended by force, has none.
	std::vector<RunVerdict> verdicts;
};

/// The most text of one verdict and of all in a file, which no reader takes above 64 KiB. A longer one is cut, and says so.
inline constexpr std::size_t MOST_VERDICT_BYTES = 3'000;
inline constexpr std::size_t MOST_VERDICTS_BYTES = 24'000;

/// How long the file of an ended game stays, for its log.
inline constexpr std::int64_t KEEP_ENDED_S = 24 * 60 * 60;

/// The id of a session: the small letters and digits of `stem`, then the first four digits of `random`.
std::string session_id(std::string_view stem, std::string_view random);

/// The value of the engine's argument `--log-file` in the command line of a game, or empty. The engine takes the last one,
/// and what follows `--` or `++` is the game's own.
std::string log_file_argument(const std::vector<std::string> &arguments);

std::string session_text(const Session &session);
/// Nothing for a text that is not a session's.
std::optional<Session> read_session(std::string_view text);

/// Writes the session's file into `folder`.
bool write_session(const std::string &folder, const Session &session);
/// Whether a session of the name `id` has a file in `folder`.
bool has_session(const std::string &folder, const std::string &id);
/// Every session with a file in `folder`, the newest first.
std::vector<Session> list_sessions(const std::string &folder);

/// Whether the session's process still runs.
bool still_runs(const Session &session);
/// Writes that the game ended at `now`: without its token, which opens nothing any more.
bool end_session(const std::string &folder, Session session, std::int64_t now);

/// Ends the sessions of `folder` whose process is gone, and removes what they left in `socket_folder`. Removes the files
/// that ended longer than `KEEP_ENDED_S` ago, and those that are no session's and as old. Gives the sessions left, as
/// `list_sessions` does.
std::vector<Session> tidy_sessions(const std::string &folder, const std::string &socket_folder, std::int64_t now);

} // namespace gubbins::remote
