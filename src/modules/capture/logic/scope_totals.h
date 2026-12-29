#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "core/logic/probe_counts.h"
#include "core/logic/rolling_stats.h"
#include "modules/capture/logic/own_time.h"
#include "modules/capture/logic/scaling_fit.h"
#include "modules/capture/logic/scope_notes.h"
#include "modules/capture/logic/scope_span.h"
#include "modules/capture/logic/sum_window.h"

namespace gubbins::capture {

/// One frame's cost scopes, every thread's together: each name's time (a scope nested in one of its own name adds its
/// call, not its time again), calls and notes (what the drain worked out of its calls' objects and results, for a name
/// whose notes are watched, and their elements), and its own time on the main thread.
/// Sized once; a clear touches only the names the frame had.
class ScopeTotals {
public:
	/// Adds `span`, with what the drain worked out for it.
	void add(const ScopeSpan &span, const SpanNotes &notes = {});
	/// Adds the own time (`OwnTimes`, in microseconds) of a span of `id` on the main thread, already added by `add`.
	void add_own(ScopeId id, std::int64_t own_usec) { own_[id] += OwnTime{ own_usec, 1 }; }
	/// Forgets the frame, in time to the names it had.
	void clear();

	double ms(ScopeId id) const { return ms_[id]; }
	std::uint32_t calls(ScopeId id) const { return calls_[id]; }
	const NoteCounts &notes(ScopeId id) const { return notes_[id]; }
	const OwnTime &own(ScopeId id) const { return own_[id]; }
	/// The names the frame had, in the order it first had them.
	std::span<const ScopeId> touched() const { return { touched_.data(), touched_count_ }; }

private:
	std::array<double, SCOPE_IDS> ms_{};
	std::array<std::uint32_t, SCOPE_IDS> calls_{};
	std::array<NoteCounts, SCOPE_IDS> notes_{};
	std::array<OwnTime, SCOPE_IDS> own_{};
	std::array<ScopeId, SCOPE_IDS> touched_{};
	std::size_t touched_count_ = 0;
};

/// The frames that ran a name.
struct RanFrames {
	std::int64_t frames = 0;

	RanFrames &operator+=(const RanFrames &other) {
		frames += other.frames;
		return *this;
	}
	RanFrames &operator-=(const RanFrames &other) {
		frames -= other.frames;
		return *this;
	}
};

/// The rolling window of each watched name's time and calls a frame, over the last `frames` frames recorded: what a
/// scope figure reads (`scope.<name>`, `.own`, `.calls`, `.active` and `.worst` after it). A name is watched while a reader
/// holds a figure of it: its window is made for the first watch and let go with the last (`unwatch`), so a recording pays only for the names read
/// now. Each recorded frame adds every watched name's totals, a name the frame did not have as 0. A name whose notes a
/// reader holds (`scope.<name>.unseen`, `.unchanged`, `.elements`, `.scaling`) is watched with its notes too: their
/// window over the same frames, and the elements and own times of its last `SCALING_CALLS` calls on the main thread,
/// counted and let go alike.
class ScopeWindows {
public:
	/// The calls the scaling of a name is fitted over.
	static constexpr std::size_t SCALING_CALLS = 1200;

	explicit ScopeWindows(std::size_t frames) : frames_(frames) { watched_.reserve(SCOPE_IDS); }

	/// Watches `id` for one more reader, making its window if it has none, and its notes' with it where `with_notes`
	/// asks for them.
	void watch(ScopeId id, bool with_notes = false);
	/// Takes back one `watch` of `id`, given alike, letting go of what no reader is left for; true where that was its
	/// notes.
	bool unwatch(ScopeId id, bool with_notes = false);
	bool watched(ScopeId id) const { return windows_[id] != nullptr; }
	/// Whether `id`'s notes are watched.
	bool notes_watched(ScopeId id) const { return windows_[id] != nullptr && windows_[id]->notes != nullptr; }

	/// Adds one finished call of the main thread to its name's scaling, where its notes are watched, with its own time
	/// (`OwnTimes`, in microseconds): the time of a scope nested in it grows with that scope's elements, not with its.
	void add_call(const ScopeSpan &span, std::int64_t own_usec);
	/// Adds one recorded frame's totals to every watched name's window.
	void push(const ScopeTotals &frame);
	/// Forgets every window's frames and calls; the names stay watched.
	void clear();

	/// The mean time a frame of `id`, in milliseconds, and its mean calls a frame, over its window: NAN for a name not
	/// watched, or with no frame recorded yet.
	double mean_ms(ScopeId id) const;
	double mean_calls(ScopeId id) const;
	/// The mean time of the frames that ran `id`, in milliseconds, over its window: NAN as `mean_ms` is, and where none did.
	double active_ms(ScopeId id) const;
	/// The longest time of `id` in one frame of its window, in milliseconds: NAN as `mean_ms` is.
	double worst_ms(ScopeId id) const;
	/// The mean own time a frame of `id` on the main thread, in milliseconds, over its window: NAN as `mean_ms` is, and
	/// for a name whose every call in the window ran on another thread.
	double mean_own_ms(ScopeId id) const;
	/// The frames in `id`'s window (0 for a name not watched).
	std::size_t frames(ScopeId id) const;

	/// `id`'s notes over its window (`NoteWindow`) and its scaling (`ScalingFit`): NAN for a name whose notes are not
	/// watched, or while they are unknown.
	double unseen_percent(ScopeId id) const;
	double unchanged_percent(ScopeId id) const;
	double mean_elements(ScopeId id) const;
	double scaling(ScopeId id) const;

private:
	struct Notes {
		explicit Notes(std::size_t frames) : window(frames), fit(SCALING_CALLS) {}
		logic::ProbeCount readers;
		NoteWindow window;
		ScalingFit fit;
	};

	struct Window {
		explicit Window(std::size_t frames) : ms(frames), calls(frames), own(frames), ran(frames) {}
		logic::ProbeCount readers;
		logic::RollingStats ms;
		logic::RollingStats calls;
		SumWindow<OwnTime> own;
		SumWindow<RanFrames> ran;
		/// Made while a reader holds the notes.
		std::unique_ptr<Notes> notes;
	};

	std::size_t frames_;
	std::array<std::unique_ptr<Window>, SCOPE_IDS> windows_{};
	std::vector<ScopeId> watched_;
};

} // namespace gubbins::capture
