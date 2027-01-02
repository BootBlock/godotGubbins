#include "core/platform/screen_rate.h"

#include <utility>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/time.hpp>

#include "core/logic/kept_screen_rate.h"

namespace gubbins::screen_rate {

namespace {

/// Reads the rate on the main thread, which waits for it: the connection to the screen is the engine's, and it lets one thread
/// at a time use it.
class EngineReader {
public:
	void ask(std::int64_t) {
		last_ = read();
		is_new_ = true;
	}
	bool claim() { return std::exchange(is_new_, false); }
	const logic::TimedRate &in_force() const { return last_; }
	static logic::TimedRate read() {
		const auto began = static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec());
		return { static_cast<double>(godot::DisplayServer::get_singleton()->screen_get_refresh_rate()), began };
	}
	void stop() { is_new_ = false; }

private:
	logic::TimedRate last_;
	bool is_new_ = false;
};

logic::KeptScreenRate<EngineReader> rate;

} // namespace

double hz(std::int64_t now_usec) {
	return rate.hz(now_usec);
}

bool is_known_since(std::int64_t usec, std::int64_t now_usec) {
	return rate.is_known_since(usec, now_usec);
}

void shut_down() {
	rate.stop();
}

} // namespace gubbins::screen_rate
