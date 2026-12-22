#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>

#include "modules/xr/logic/frame_log.h"
#include "modules/xr/logic/load_rule.h"
#include "modules/xr/logic/refresh_interval.h"

namespace gubbins::xr {

/// The OpenXR session's states, as the engine tells them; NONE while no session runs.
enum class SessionState : std::uint8_t { NONE, IDLE, READY, SYNCHRONISED, VISIBLE, FOCUSED, STOPPING, LOST };

/// The headset's figures, in the order `xr.<member>` lists them.
enum class FigureId : std::uint8_t {
	WAIT,
	RENDER_SUBMIT,
	PERIOD,
	REFRESH,
	INTERVAL,
	LEAD,
	LATE_FRAMES,
	LATE_REFRESHES,
	SHOULD_RENDER,
};
inline constexpr std::size_t FIGURE_COUNT = 9;

/// Why a figure has no value.
enum class Reason : std::uint8_t {
	AVAILABLE,
	MODULE_OFF,
	MEASURE_OFF,
	IN_EDITOR,
	OPENXR_OFF,
	NO_SESSION,
	NOT_FOCUSED,
	NOT_READ_YET,
	NO_REFRESH_RATE,
	NO_CLOCK,
	NOTHING_SUBMITTED,
};
inline constexpr std::size_t REASON_COUNT = 11;

/// The text of `reason`, a key for the host's translation; empty for `AVAILABLE`.
std::string_view reason_key(Reason reason);
/// The reason a run in `state` measures no headset; `AVAILABLE` where it measures one.
Reason reason_of(LoadState state);

/// A figure's value, or why it has none.
struct Reading {
	double value = std::numeric_limits<double>::quiet_NaN();
	Reason reason = Reason::NOT_READ_YET;

	bool available() const { return reason == Reason::AVAILABLE; }
};

/// The headset's state and its newest frames: what the OpenXR wrapper feeds and every reader reads. The main thread
/// alone uses it, but for `submits`, which the render thread fills. While no reader holds it, it reads no frame, except
/// the first focused ones of a session whose runtime reports no refresh rate, which give the interval.
class Headset {
public:
	/// The focused frames whose periods settle the interval where the runtime reports no rate: over a second at 90 Hz.
	static constexpr std::int32_t SETTLING_FRAMES = 120;
	/// The span a figure is taken over.
	static constexpr std::int64_t SPAN_USEC = 1'000'000;

	void set_load(LoadState load) { load_ = load; }
	LoadState load() const { return load_; }

	/// The session is in `state`, and the runtime reports `hertz` (0: no rate).
	void session(SessionState state, double hertz);
	/// The runtime changed its refresh rate.
	void rate(double hertz);
	/// Whether the runtime converts its times to the engine's clock.
	void set_clock(bool offered) { clock_ = offered; }
	SessionState state() const { return state_; }
	bool running() const { return state_ >= SessionState::READY && state_ < SessionState::STOPPING; }
	bool focused() const { return state_ == SessionState::FOCUSED; }

	void hold();
	void release();
	bool held() const { return holds_ > 0; }
	/// Whether the next frame is read at all.
	bool reads_frames() const { return holds_ > 0 || settling_ > 0; }

	void wait_begins(std::int64_t now_usec) { log_.wait_begins(now_usec); }
	/// Takes what the runtime said as it let the frame go on (its `focused` is set here). Returns the frame's number for
	/// the render thread, or 0 where no reader holds the headset.
	std::uint64_t wait_ends(WaitResult result);
	SubmitQueue &submits() { return submits_; }

	/// The refresh interval in milliseconds, or 0 while no session runs or it is not known.
	double interval_ms() const { return running() ? static_cast<double>(interval_.nanoseconds()) / 1e6 : 0.0; }
	double refresh_rate() const { return interval_.rate(); }
	/// Whether `interval_ms` changed since the last call, so its readers are told once.
	bool take_interval_change();

	/// The figures' span up to `now_usec`, with every submission that came.
	FrameSummary summarise(std::int64_t now_usec);
	Reading read(FigureId figure, const FrameSummary &summary) const;
	const FrameLog &log() const { return log_; }

private:
	void settle();
	/// Gives every submission that came to its frame.
	void take_submissions();

	LoadState load_ = LoadState::MODULE_OFF;
	SessionState state_ = SessionState::NONE;
	bool clock_ = false;
	std::int32_t holds_ = 0;
	std::int32_t settling_ = 0;
	double told_interval_ms_ = 0.0;
	RefreshInterval interval_;
	FrameLog log_;
	SubmitQueue submits_;
};

} // namespace gubbins::xr
