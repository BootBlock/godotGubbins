#include "modules/remote/fixed_time.h"

#include <chrono>
#include <cstddef>
#include <string>
#include <vector>

#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/running_tree.h"
#include "core/text.h"
#include "modules/remote/platform/system.h"
#include "modules/remote/time_control.h"

namespace gubbins::remote {

namespace {

/// The longest rest in one frame. A held game keeps drawing, and its nodes that a pause does not stop go on.
constexpr std::chrono::milliseconds REST{ 5 };

std::optional<std::int64_t> asked_frames() {
	// The engine takes this argument out of the command line that it gives a script.
	const std::vector<std::string> arguments = command_line();
	std::optional<std::int64_t> frames;
	for (std::size_t index = 0; index + 1 < arguments.size() && arguments[index] != "--" && arguments[index] != "++"; ++index) {
		if (arguments[index] == "--fixed-fps") {
			frames = string_of(arguments[index + 1]).to_int();
		}
	}
	return frames.value_or(0) > 0 ? frames : std::nullopt;
}

} // namespace

bool FixedTime::rests_ = false;
bool FixedTime::is_busy_ = false;
std::mutex FixedTime::mutex_;
std::condition_variable FixedTime::woken_;
bool FixedTime::is_woken_ = false;

std::optional<std::int64_t> FixedTime::frames_a_second() {
	static const std::optional<std::int64_t> frames = asked_frames();
	return frames;
}

void FixedTime::begin() {
	godot::SceneTree *tree = running_tree();
	if (tree != nullptr && !rests_ && frames_a_second().has_value()) {
		tree->connect("process_frame", callable_mp_static(&FixedTime::on_frame));
		rests_ = true;
	}
}

void FixedTime::end() {
	if (godot::SceneTree *tree = rests_ ? running_tree() : nullptr) {
		tree->disconnect("process_frame", callable_mp_static(&FixedTime::on_frame));
	}
	rests_ = false;
	is_busy_ = false;
}

void FixedTime::wake() {
	{
		const std::lock_guard lock(mutex_);
		is_woken_ = true;
	}
	woken_.notify_one();
}

void FixedTime::on_frame() {
	if (is_busy_ || TimeControl::is_stepping() || TimeControl::paused_by() != PausedBy::AGENT) {
		return;
	}
	std::unique_lock lock(mutex_);
	woken_.wait_for(lock, REST, [] { return is_woken_; });
	is_woken_ = false;
}

} // namespace gubbins::remote
