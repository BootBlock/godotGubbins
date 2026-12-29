#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "modules/remote/logic/token.h"

namespace gubbins::remote {

/// What the link asks of the operating system beside its socket. Each path is UTF-8.

/// Fills `bytes` with random bytes of the operating system, or answers false where it gives none.
bool random_bytes(TokenBytes &bytes);

/// The folder that only the user who runs this process may read, and that both ends of the link find: `godotGubbins` in
/// the user's local application data on Windows. On Linux in `$XDG_RUNTIME_DIR`, or where that is not set or not the
/// user's, in `/run/user/<user id>`, its usual value, or else `/tmp/godotGubbins-<user id>`. Made where it is missing. Empty where it cannot be made, or is not the user's own.
std::string private_folder();

/// The folder `name` inside the private folder `folder`, made where it is missing. Empty where that fails.
std::string private_subfolder(const std::string &folder, std::string_view name);

/// The address of the socket of the session `id`. `random` is a text that nobody can guess.
std::string socket_address(const std::string &folder, std::string_view id, std::string_view random);

/// Removes what a socket whose process ended has left at `address` in `folder`. Any other address is left alone.
void remove_dead_socket(const std::string &folder, const std::string &address);

/// Writes a file that only the user may read, whole or not at all.
bool write_private_file(const std::string &path, std::string_view text);

/// The text of a file, or nothing where it cannot be read or is larger than `most_bytes`.
std::optional<std::string> read_file(const std::string &path, std::size_t most_bytes);

/// The whole command line of this process, the program first. The engine keeps some of its own arguments from a script.
std::vector<std::string> command_line();

/// Ends this process at once, with nothing written and nobody asked.
void end_own_process();

/// This process's id.
std::int64_t own_process_id();

/// When the process `id` started, as a number that no later process with the same id has. Nothing where no such process
/// runs.
std::optional<std::uint64_t> process_start(std::int64_t id);

/// A message window that the operating system shows for this process, as `OS.alert` opens one.
struct SystemDialog {
	std::string title;
	/// Nothing for a window that keeps its text to itself.
	std::optional<std::string> text;
};
/// The open ones, from any thread. Nothing where this system does not tell.
std::optional<std::vector<SystemDialog>> system_dialogs();

/// Names the calling thread, for a debugger and for the check that no such thread runs without a link.
void name_this_thread(const char *name);

} // namespace gubbins::remote
