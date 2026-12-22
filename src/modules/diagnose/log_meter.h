#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <godot_cpp/classes/logger.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/string.hpp>

#include "modules/diagnose/logic/log_tally.h"

namespace gubbins {

/// Hears each message that the engine prints, on the thread that prints it, and counts it while it is held. Errors,
/// warnings and what `printerr` writes are not counted: a game must report those.
///
/// The engine keeps its loggers in a list that it reads with no lock, so to add or to remove one while another thread
/// prints is not safe. So this is added once, at the first hold, and stays until the library unloads. Before the first
/// hold it is not there at all; between two holds a message costs one call and one read of a flag.
class LogMeter : public godot::Logger {
	GDCLASS(LogMeter, godot::Logger)

protected:
	static void _bind_methods() {}

public:
	/// Starts to count, from nothing at the first holder. The main thread, as are `release` and `shut_down`.
	static void acquire();
	static void release();
	/// The count of the holders, or null while there are none.
	static const diagnose::LogTally *tally();
	/// Takes it out of the engine as the library unloads.
	static void shut_down();

	void _log_message(const godot::String &message, bool error) override;

private:
	static godot::Ref<LogMeter> shared_;
	static std::int64_t holders_;

	std::atomic<bool> held_{ false };
	diagnose::LogTally tally_;
};

} // namespace gubbins
