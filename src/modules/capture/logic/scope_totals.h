#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "core/logic/rolling_stats.h"
#include "modules/capture/logic/scope_span.h"

namespace gubbins::capture {

/// One frame's cost scopes, every thread's together: each name's time (a scope nested in one of its own name adds its
/// call, not its time again) and calls. Sized once; a clear touches only the names the frame had.
class ScopeTotals {
public:
	void add(const ScopeSpan &span);
	/// Forgets the frame, in time to the names it had.
	void clear();

	double ms(ScopeId id) const { return ms_[id]; }
	std::uint32_t calls(ScopeId id) const { return calls_[id]; }
	/// The names the frame had, in the order it first had them.
	std::span<const ScopeId> touched() const { return { touched_.data(), touched_count_ }; }

private:
	std::array<double, SCOPE_IDS> ms_{};
	std::array<std::uint32_t, SCOPE_IDS> calls_{};
	std::array<ScopeId, SCOPE_IDS> touched_{};
	std::size_t touched_count_ = 0;
};

/// The rolling window of each watched name's time and calls a frame, over the last `frames` frames recorded: what a
/// scope figure reads (`scope.<name>`, `scope.<name>.calls`). A name is watched once a figure names it, its window
/// made then (never in a frame); each recorded frame adds every watched name's totals, a name the frame did not have as
/// 0.
class ScopeWindows {
public:
	explicit ScopeWindows(std::size_t frames) : frames_(frames) { watched_.reserve(SCOPE_IDS); }

	/// Watches `id`, making its window if it has none.
	void watch(ScopeId id);
	bool watched(ScopeId id) const { return windows_[id] != nullptr; }

	/// Adds one recorded frame's totals to every watched name's window.
	void push(const ScopeTotals &frame);
	/// Forgets every window's frames; the names stay watched.
	void clear();

	/// The mean time a frame of `id`, in milliseconds, and its mean calls a frame, over its window: NAN for a name not
	/// watched, or with no frame recorded yet.
	double mean_ms(ScopeId id) const;
	double mean_calls(ScopeId id) const;
	/// The frames in `id`'s window (0 for a name not watched).
	std::size_t frames(ScopeId id) const;

private:
	struct Window {
		explicit Window(std::size_t frames) : ms(frames), calls(frames) {}
		logic::RollingStats ms;
		logic::RollingStats calls;
	};

	std::size_t frames_;
	std::array<std::unique_ptr<Window>, SCOPE_IDS> windows_{};
	std::vector<ScopeId> watched_;
};

} // namespace gubbins::capture
