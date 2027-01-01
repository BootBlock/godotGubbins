#pragma once

#include <atomic>
#include <thread>

#include <godot_cpp/variant/string.hpp>

#include "core/log_listener.h"
#include "modules/remote/logic/log_matches.h"
#include "modules/remote/logic/log_ring.h"

namespace gubbins::remote {

/// Keeps the last messages of the game while a link is open, each copied once on the thread that prints it.
class LogKeeper : public LogReader {
public:
	/// The one keeper, which lives until the library unloads, as each reader of the listener must.
	static LogKeeper &shared();

	/// The main thread's: from now on it knows that thread. `clean` is for a text that is cut.
	void start(LogRing::Clean clean);
	void stop();

	const LogRing &ring() const { return ring_; }
	/// The main thread's, each time it serves the link.
	void main_goes_on() { ring_.main_goes_on(); }

	/// Gives each message to the watches too, until null. They must live as long as the keeper reads. The main thread's.
	void tell(LogMatches *matches) { matches_.store(matches, std::memory_order_release); }

	void on_message(const godot::String &message, bool error) override;
	void on_error(const LogError &error) override;

private:
	void keep(LogEntry entry);
	bool is_main_thread() const { return std::this_thread::get_id() == main_thread_; }

	std::thread::id main_thread_;
	LogRing ring_;
	std::atomic<LogMatches *> matches_{ nullptr };
};

} // namespace gubbins::remote
