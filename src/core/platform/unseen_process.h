#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

/// Programs whose windows open on a desktop that no screen shows: nobody sees one, and none takes the keyboard or the
/// mouse of the person at the computer. The graphics card draws there as it does on a screen. Every call is the main
/// thread's.
namespace gubbins::unseen_process {

/// Whether the system can have such a desktop.
bool is_supported();

/// Starts `program` with `arguments`. Answers its process id, or -1 where there is no such desktop or the program did not
/// start. It ends when this program does.
std::int32_t start(const std::string &program, const std::vector<std::string> &arguments);

/// Whether `start` started the process `id`.
bool is_known(std::int32_t id);
/// The exit code of that process, or nothing while it runs.
std::optional<std::int32_t> exit_code(std::int32_t id);
void stop(std::int32_t id);

/// Whether this program's own windows are on a desktop that no screen shows.
bool is_unseen();

} // namespace gubbins::unseen_process
