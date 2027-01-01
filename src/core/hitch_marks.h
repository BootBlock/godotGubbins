#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include <godot_cpp/variant/string.hpp>

namespace gubbins {

class GubbinsSampler;

/// The hitch recorder as a board reaches it, which the capture module registers while it runs (`set_hitch_marks`), so
/// Redline holds it and marks its hitches without depending on Capture: a board holds it while shown, and draws a
/// marker on its frame graphs at each hitch's frame.
class HitchMarks {
public:
	virtual ~HitchMarks() = default;

	/// Holds the recorder for a board that is shown: false, with nothing held, where the project turns the hitch
	/// recorder off (`gubbins/capture/hitches`).
	virtual bool hold() = 0;
	/// Lets go of a hold `hold` took.
	virtual void release() = 0;
	/// The sampler whose frames the marks count, while the recorder is held (else null): a board marks only graphs of
	/// that sampler's history.
	virtual const GubbinsSampler *sampler() const = 0;
	/// The frame each hitch kept peaked in (the sampler's count of frames timed, so its place among a graph's samples),
	/// oldest first; nothing is allocated as a hitch is recorded.
	virtual std::span<const std::int64_t> frames() const = 0;
	/// The frame that the hitch being recorded now peaked in so far, or -1 for none: `frames` has it once it is whole.
	virtual std::int64_t open_frame() const = 0;
	/// The most hitches it keeps, so a board sizes what it marks with once.
	virtual std::size_t most() const = 0;
	/// What the marker of the hitch that peaked in `frame` says: its largest part and its costliest scope, made as it is
	/// asked for (empty where no hitch kept or open peaked there).
	virtual godot::String tooltip(std::int64_t frame) const = 0;

	/// The frame time that a frame gets a mark over, now, in milliseconds, or 0 while none can get one.
	virtual double over_ms() const = 0;

	/// The same as plain values, in English. Empty where no hitch kept peaked there.
	struct Note {
		double peak_ms = 0.0;
		godot::String part;
		/// It is long against the frames before it, and not only longer than a limit of `add_limit`.
		bool is_long_here = false;
		/// Empty where no scope ran.
		godot::String scope;
		/// When the frame began, in microseconds since the start of the engine (`Time.get_ticks_usec`).
		std::int64_t began_usec = 0;
	};
	virtual Note note(std::int64_t frame) const = 0;
	/// Whether enough frames came to tell which one is long against them. Before that, only a limit of `add_limit` counts.
	virtual bool is_warmed_up() const = 0;
	/// A frame of `limit_ms` or longer is a hitch too, until each `add_limit` had its `drop_limit`. The lowest one counts,
	/// and 0 changes nothing. Call them only while the recorder is held.
	virtual void add_limit(double limit_ms) = 0;
	virtual void drop_limit(double limit_ms) = 0;

protected:
	HitchMarks() = default;
	HitchMarks(const HitchMarks &) = default;
	HitchMarks &operator=(const HitchMarks &) = default;
};

/// Registers the hitch recorder the boards hold (null while Capture does not run): its module calls it as it starts
/// and as it unloads.
void set_hitch_marks(HitchMarks *marks);
/// The hitch recorder the boards hold, or null.
HitchMarks *hitch_marks();

} // namespace gubbins
