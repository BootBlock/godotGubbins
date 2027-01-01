#include "modules/remote/logic/frame_text.h"

#include <array>
#include <cmath>
#include <cstdio>

namespace gubbins::remote {

namespace {

constexpr double MSEC_A_SECOND = 1'000.0;

std::string ms_text(double ms) {
	std::array<char, 32> text{};
	std::snprintf(text.data(), text.size(), "%.2f ms", ms);
	return text.data();
}

} // namespace

std::string frame_text(const logic::FrameReading &frame, const std::string &held_by) {
	std::string text = std::string("\nState of the frame: ") + logic::words_of(frame.state) + ".";
	if (frame.state == logic::FrameState::MEASURING) {
		return text;
	}
	text += " Mean " + ms_text(frame.times.mean_ms) + ", slowest 1 % " + ms_text(frame.times.slowest_ms) + ", work " + ms_text(frame.times.work_ms);
	if (frame.budget_ms > 0.0) {
		text += ", budget " + ms_text(frame.budget_ms);
	}
	if (frame.pace.held()) {
		text += ". Held by " + held_by + " at " + std::to_string(std::lround(MSEC_A_SECOND / frame.pace.cap_ms)) + " FPS";
	}
	return text + ".";
}

} // namespace gubbins::remote
