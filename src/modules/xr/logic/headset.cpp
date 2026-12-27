#include "modules/xr/logic/headset.h"

#include <cmath>

namespace gubbins::xr {

namespace {

constexpr std::array<std::string_view, REASON_COUNT> REASON_KEYS{
	"",
	"The XR module is switched off.",
	"The project does not measure a headset (gubbins/xr/enabled is off).",
	"The editor does not measure a headset.",
	"OpenXR is off in the project (xr/openxr/enabled).",
	"No OpenXR session runs.",
	"The headset's session does not have the player's focus.",
	"Not read yet.",
	"The runtime does not report its refresh rate.",
	"The runtime does not convert its times to the game's clock.",
	"No frame was submitted with something to show.",
};

Reading known(double value) {
	return { value, Reason::AVAILABLE };
}

Reading unknown(Reason reason) {
	Reading reading;
	reading.reason = reason;
	return reading;
}

/// `value`, or `reason` where it is not a number.
Reading known_or(double value, Reason reason) {
	return std::isnan(value) ? unknown(reason) : known(value);
}

} // namespace

std::string_view reason_key(Reason reason) {
	const auto index = static_cast<std::size_t>(reason);
	return index < REASON_KEYS.size() ? REASON_KEYS[index] : std::string_view();
}

Reason reason_of(LoadState state) {
	switch (state) {
		case LoadState::MODULE_OFF:
			return Reason::MODULE_OFF;
		case LoadState::MEASURE_OFF:
			return Reason::MEASURE_OFF;
		case LoadState::EDITOR:
			return Reason::IN_EDITOR;
		case LoadState::OPENXR_OFF:
			return Reason::OPENXR_OFF;
		case LoadState::MEASURES:
			break;
	}
	return Reason::AVAILABLE;
}

void Headset::session(SessionState state, double hertz) {
	state_ = state;
	log_.break_run();
	if (!running()) {
		interval_.reset();
		settling_ = 0;
		return;
	}
	interval_.set_rate(hertz);
	settle();
}

void Headset::rate(double hertz) {
	interval_.set_rate(hertz);
	settle();
}

void Headset::settle() {
	settling_ = focused() && interval_.rate() <= 0.0 ? SETTLING_FRAMES : 0;
}

void Headset::hold() {
	if (holds_++ == 0) {
		log_.clear();
	}
}

void Headset::release() {
	if (holds_ > 0) {
		--holds_;
	}
}

std::uint64_t Headset::wait_ends(WaitResult result) {
	result.focused = focused();
	if (result.focused) {
		interval_.offer_period(result.period_ns);
		settling_ -= settling_ > 0 ? 1 : 0;
	}
	if (!held()) {
		return 0;
	}
	// Each frame, for the queue has room for a few frames and a reader may sum them once a second.
	take_submissions();
	return log_.wait_ends(result, interval_.nanoseconds());
}

bool Headset::take_interval_change() {
	const double now_ms = interval_ms();
	const bool changed = now_ms != told_interval_ms_;
	told_interval_ms_ = now_ms;
	return changed;
}

void Headset::take_submissions() {
	SubmitTime time;
	while (submits_.pop(time)) {
		log_.submitted(time);
	}
}

FrameSummary Headset::summarise(std::int64_t now_usec) {
	take_submissions();
	return log_.summarise(now_usec, SPAN_USEC);
}

Reading Headset::read(FigureId figure, const FrameSummary &summary) const {
	if (load_ != LoadState::MEASURES) {
		return unknown(reason_of(load_));
	}
	if (!running()) {
		return unknown(Reason::NO_SESSION);
	}
	if (figure == FigureId::REFRESH) {
		return interval_.rate() > 0.0 ? known(interval_.rate()) : unknown(Reason::NO_REFRESH_RATE);
	}
	if (figure == FigureId::INTERVAL) {
		return interval_.nanoseconds() > 0 ? known(interval_ms()) : unknown(Reason::NOT_READ_YET);
	}
	if (!focused()) {
		return unknown(Reason::NOT_FOCUSED);
	}
	if (summary.frames == 0) {
		return unknown(Reason::NOT_READ_YET);
	}
	switch (figure) {
		case FigureId::WAIT:
			return known_or(summary.wait_ms, Reason::NOT_READ_YET);
		case FigureId::RENDER_SUBMIT:
			return known_or(summary.submit_ms, Reason::NOTHING_SUBMITTED);
		case FigureId::PERIOD:
			return known_or(summary.period_ms, Reason::NOT_READ_YET);
		case FigureId::LEAD:
			return known_or(summary.lead_ms, clock_ ? Reason::NOT_READ_YET : Reason::NO_CLOCK);
		case FigureId::LATE_FRAMES:
			return known(summary.late_frames);
		case FigureId::LATE_REFRESHES:
			return known(summary.late_refreshes);
		case FigureId::SHOULD_RENDER:
			return known(log_.at(log_.count() - 1).should_render ? 1.0 : 0.0);
		case FigureId::REFRESH:
		case FigureId::INTERVAL:
			break;
	}
	return unknown(Reason::NOT_READ_YET);
}

} // namespace gubbins::xr
