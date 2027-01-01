#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

#include <godot_cpp/classes/logger.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/script_backtrace.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/logic/log_kind.h"

namespace gubbins {

/// An error or a warning, as the engine reports it.
struct LogError {
	const godot::String &function;
	const godot::String &file;
	std::int32_t line;
	const godot::String &code;
	const godot::String &rationale;
	godot::Logger::ErrorType type;
	const godot::TypedArray<godot::Ref<godot::ScriptBacktrace>> &traces;
};

/// The kind of an error that the engine reports as `type`.
logic::LogKind log_kind_of(godot::Logger::ErrorType type);

/// The stack of the scripts that run, or null where none does. Godot gives an entry for each script language, also for one
/// that runs nothing, so `traces` with an entry does not say that a script runs.
godot::Ref<godot::ScriptBacktrace> running_trace(const godot::TypedArray<godot::Ref<godot::ScriptBacktrace>> &traces);

/// One that reads what the engine prints while it is added to the `LogListener`. It is called on the thread that prints,
/// so also on several at once. What it prints itself is told to no reader.
class LogReader {
public:
	virtual ~LogReader() = default;
	/// A line of the game's output, or with `error` what `printerr` writes.
	virtual void on_message(const godot::String &message, bool error) = 0;
	virtual void on_error(const LogError & /*error*/) {}
};

/// The suite's one listener of the engine's log, for each module that reads it.
///
/// The engine keeps its loggers in a list that it reads with no lock, so to add or to remove one while another thread
/// prints is not safe. So this is added once, for the first reader, and stays until the library unloads. Before the
/// first reader it is not there at all. While nobody reads, a message costs one call and one look at the readers.
class LogListener : public godot::Logger {
	GDCLASS(LogListener, godot::Logger)

protected:
	static void _bind_methods() {}

public:
	/// Starts to tell `reader`. The main thread's, as are `remove`, `is_added` and `shut_down`. `reader` must live until the
	/// library unloads, because another thread may still be in it when `remove` returns.
	static void add(LogReader &reader);
	static void remove(LogReader &reader);
	/// Whether the engine has the listener.
	static bool is_added() { return shared_.is_valid(); }
	/// Takes it out of the engine as the library unloads.
	static void shut_down();

	void _log_message(const godot::String &message, bool error) override;
	void _log_error(const godot::String &function, const godot::String &file, std::int32_t line, const godot::String &code,
			const godot::String &rationale, bool editor_notify, std::int32_t error_type,
			const godot::TypedArray<godot::Ref<godot::ScriptBacktrace>> &script_backtraces) override;

private:
	/// Diagnose's count, the link's log, a benchmark's run, and the errors of code that loads again.
	static constexpr std::size_t MOST_READERS = 4;

	template <typename Tell>
	void tell_each(const Tell &tell);

	static godot::Ref<LogListener> shared_;
	std::array<std::atomic<LogReader *>, MOST_READERS> readers_{};
};

} // namespace gubbins
