#pragma once

#include <cstdint>

#include <godot_cpp/variant/string.hpp>

#include "core/log_listener.h"
#include "modules/diagnose/logic/log_tally.h"

namespace gubbins {

/// Counts each message that a game prints, on the thread that prints it, while it is held. Errors, warnings and what
/// `printerr` writes are not counted: a game must report those. Between two holds it reads nothing.
class LogMeter : public LogReader {
public:
	/// Starts to count, from nothing at the first holder. The main thread's, as is `release`.
	static void acquire();
	static void release();
	/// The count of the holders, or null while there are none.
	static const diagnose::LogTally *tally();

	void on_message(const godot::String &message, bool error) override;

private:
	/// The one meter, which lives until the library unloads, as each reader of the listener must.
	static LogMeter &shared();
	static std::int64_t holders_;

	diagnose::LogTally tally_;
};

} // namespace gubbins
