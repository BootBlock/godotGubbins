#pragma once

#include <memory>
#include <string>

#include "modules/remote/logic/desk.h"
#include "modules/remote/logic/session_file.h"

namespace gubbins::remote {

/// The open link of this game: its session file, its log and its desk, which it serves on the main thread. There is none
/// until somebody asks for it from outside the game: no project setting and no script opens one.
class RemoteLink {
public:
	/// The environment variable that asks for a link: "1", or for a game that belongs to the program that starts it, a
	/// one-time value of that program's in the form of a token (`token_text`).
	static constexpr const char *ENVIRONMENT = "GUBBINS_PITWALL";
	/// Set to anything, it asks for a game whose window stays minimised and never takes the focus.
	static constexpr const char *BEHIND_ENVIRONMENT = "GUBBINS_PITWALL_BEHIND";

	/// Set to anything, it asks to hold a game before its first physics step.
	static constexpr const char *HELD_ENVIRONMENT = "GUBBINS_PITWALL_HELD";

	/// A whole number: the seed of the engine's global random numbers.
	static constexpr const char *SEED_ENVIRONMENT = "GUBBINS_PITWALL_SEED";

	/// Whether the one who starts the game wants it behind the person's windows.
	static bool starts_behind();
	/// The engine reads the settings of the first window after this. A project's file keeps its own.
	static void stay_behind();

	/// Opens the link where the environment asks for one and this is not the editor. Without it this is one read of the
	/// environment, and nothing is made.
	static void open_if_asked();
	/// Closes the link and marks its session as ended.
	static void close();
	/// The open link, or null.
	static const RemoteLink *running() { return running_.get(); }

	const std::string &session_id() const { return session_.id; }

	~RemoteLink();
	RemoteLink(const RemoteLink &) = delete;
	RemoteLink &operator=(const RemoteLink &) = delete;

private:
	RemoteLink() = default;

	/// Opens everything, or answers false with the reason in `problem`.
	bool open(const std::string &asked, std::string &problem);
	/// The main thread's: serves the desk now, and again in the next frame while work is left.
	static void serve();

	static std::unique_ptr<RemoteLink> running_;

	std::string sessions_;
	Session session_;
	std::unique_ptr<Desk> desk_;
};

} // namespace gubbins::remote
