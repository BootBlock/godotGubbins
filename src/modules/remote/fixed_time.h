#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>

namespace gubbins::remote {

/// A game that the engine runs with `--fixed-fps`: each frame has the same length in the game, and the engine does not wait
/// for real time. A held one would use a whole processor core for nothing, so it rests in each frame until a request comes.
class FixedTime {
public:
	/// The frames of a second of the game, or nothing for a game in real time.
	static std::optional<std::int64_t> frames_a_second();

	/// Lets a held game rest, where it has fixed time and a tree. The main thread's, with each request, as only a request holds a game.
	static void begin();
	static void end();
	/// Ends a rest, as a request waits for the main thread. The worker's.
	static void wake();
	/// Whether the main thread still works on requests, and so must not rest.
	static void set_busy(bool is_busy) { is_busy_ = is_busy; }

private:
	static void on_frame();

	static bool rests_;
	static bool is_busy_;
	static std::mutex mutex_;
	static std::condition_variable woken_;
	static bool is_woken_;
};

} // namespace gubbins::remote
