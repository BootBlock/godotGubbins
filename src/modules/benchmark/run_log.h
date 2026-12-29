#pragma once

#include <cstdint>

#include "core/log_listener.h"
#include "modules/benchmark/logic/message_list.h"

namespace gubbins {

/// Keeps the errors and warnings that the game prints while a run holds it, on the thread that prints each. Runs at the
/// same time share it.
class RunLog : public LogReader {
public:
	/// Starts to keep, from nothing at the first holder. The main thread's, as is `release`.
	static void acquire();
	static void release();
	static benchmark::MessageList::Found found() { return shared().messages_.found(); }

	/// The game's output and its `printerr` are no fault that the engine knows of.
	void on_message(const godot::String & /*message*/, bool /*error*/) override {}
	void on_error(const LogError &error) override;

private:
	/// Lives until the library unloads, as each reader of the listener must.
	static RunLog &shared();
	static std::int64_t holders_;

	benchmark::MessageList messages_;
};

} // namespace gubbins
