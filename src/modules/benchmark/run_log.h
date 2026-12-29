#pragma once

#include <memory>
#include <mutex>
#include <vector>

#include "core/log_listener.h"
#include "modules/benchmark/logic/message_list.h"

namespace gubbins {

/// Gives the errors and warnings that the game prints to the list of each run that listens, on the thread that prints
/// each. With no list it reads nothing.
class RunLog : public LogReader {
public:
	/// Fills `list` from now on. The main thread's, as is `remove`.
	static void add(const std::shared_ptr<benchmark::MessageList> &list);
	static void remove(const std::shared_ptr<benchmark::MessageList> &list);

	/// The game's output and its `printerr` are no fault that the engine knows of.
	void on_message(const godot::String & /*message*/, bool /*error*/) override {}
	void on_error(const LogError &error) override;

private:
	/// Lives until the library unloads, as each reader of the listener must.
	static RunLog &shared();

	std::mutex lock_;
	std::vector<std::shared_ptr<benchmark::MessageList>> lists_;
};

} // namespace gubbins
