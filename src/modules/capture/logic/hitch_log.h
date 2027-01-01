#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "core/logic/fixed_ring.h"
#include "core/logic/frame_split.h"
#include "modules/capture/capture_settings.h"
#include "modules/capture/logic/capture_record.h"
#include "modules/capture/logic/hitch_detector.h"
#include "modules/capture/logic/scope_span.h"
#include "modules/capture/logic/scope_totals.h"

namespace gubbins::capture {

/// What the hitch log keeps, from the Project Settings `gubbins/capture/hitch_*` (their defaults are
/// `capture_settings.h`'s).
struct HitchSettings {
	HitchThresholds thresholds;
	/// The frames kept before a hitch.
	std::size_t pre_roll = static_cast<std::size_t>(DEFAULT_HITCH_PRE_ROLL);
	/// The frames kept after a hitch's run ends (at least one).
	std::size_t post_roll = static_cast<std::size_t>(DEFAULT_HITCH_POST_ROLL);
	/// The scope spans one hitch keeps: at most half of them for its pre-roll, the rest for its run and post-roll.
	std::size_t max_spans = static_cast<std::size_t>(DEFAULT_HITCH_MAX_SPANS);
	/// The hitches kept, the oldest replaced.
	std::size_t keep = static_cast<std::size_t>(DEFAULT_HITCH_KEEP);
	/// The counters each frame keeps.
	std::size_t counters = 0;

	bool operator==(const HitchSettings &other) const = default;
};

/// The part of a frame that took the longest: physics, process, draw, or the wait for the pace past them.
enum class HitchPart : std::uint8_t { PHYSICS, PROCESS, DRAW, WAIT };

HitchPart largest_part(const logic::FrameParts &frame);
/// The text of `part`: `physics`, `process`, `draw` or `wait`.
const char *hitch_part_name(HitchPart part);

/// A scope's time and calls in a hitch's peak frame, every thread together.
struct HitchScope {
	ScopeId id = 0;
	double ms = 0.0;
	std::uint32_t calls = 0;
};

/// What a hitch is, besides its frames: where its run and its peak lie in its record, the medians it was judged
/// against, and its peak frame's costliest scopes.
struct HitchSummary {
	/// The scopes kept, the costliest first.
	static constexpr std::size_t TOP_SCOPES = 5;

	/// Its number among the hitches the log has recorded, from 1.
	std::uint64_t serial = 0;
	/// The frame number its caller gave for its peak frame (the sampler's count of frames timed), and for its run's
	/// first frame.
	std::int64_t frame_number = 0;
	std::int64_t first_frame_number = 0;
	/// The index in its record of its run's first frame (so the frames of the pre-roll before it) and of its peak, the
	/// run's longest frame.
	std::uint32_t first = 0;
	std::uint32_t peak = 0;
	/// The frames of its run (consecutive hitch frames) and of its post-roll.
	std::uint32_t run_frames = 0;
	std::uint32_t post_roll_frames = 0;
	/// The median frame and work, in milliseconds, its first frame was judged against.
	double median_frame_ms = 0.0;
	double median_work_ms = 0.0;
	/// The costliest scopes of its peak frame, by time: `top_scope_count` of them.
	std::array<HitchScope, TOP_SCOPES> top_scopes{};
	std::size_t top_scope_count = 0;
	/// Spans of its run and post-roll not kept: past the pre-roll's room in its first frame, or past its record's.
	std::uint32_t dropped_spans = 0;
};

/// A hitch the log keeps: its frames, as a capture keeps them (so a capture's export writes it unchanged), and its
/// summary.
struct Hitch {
	std::shared_ptr<CaptureRecord> record;
	HitchSummary summary;
};

/// A counter that changed over a hitch: from the frame before its run (its first frame where it has no pre-roll) to
/// its run's last frame.
struct CounterChange {
	std::size_t counter = 0;
	double before = 0.0;
	double after = 0.0;
};

/// The counters of `hitch` that changed over it (an unread value is passed over), in the order of `order` (counter
/// indexes; the pipeline compiles first, say), then the rest in their own order.
std::vector<CounterChange> counter_changes(const Hitch &hitch, std::span<const std::size_t> order);

/// The hitch recorder's logic, fed each frame the recording closes (its spans, then its parts, counters and scope
/// totals) with no clock of its own.
///
/// Every frame goes into a pre-roll held in two `CaptureRecord`s of `pre_roll + 1` frames and half of `max_spans` spans
/// each, written in turn: the one filled last holds the frames before the one being filled, so the newest
/// `pre_roll` frames are always held whole while their spans fit (a frame's spans wait for its close in a staging list
/// of the same room; past it, its later spans are dropped). A frame judged a hitch (`HitchDetector`) opens a hitch in
/// the oldest of `keep` slots: the pre-roll (the newest frames before it whose spans fit half of `max_spans`) and the
/// frame are copied into the slot's record, and every frame after goes into it too. Consecutive hitch frames are one
/// hitch, its run; the first frame that is not a hitch starts its post-roll, and the hitch is
/// recorded once `post_roll` frames have passed, when its record is full, or when a hitch frame in its post-roll opens
/// the next hitch. Every slot's storage is made as the log is and reused, unless a hitch handed out still holds its
/// record: it is then left to its holder and the slot takes a spare, made off the frame by `prepare_spares` when the
/// hitch was handed out, so no frame makes a record (one is made in the frame only where no spare was prepared, or
/// where more than `OPENS_BETWEEN_PREPARATIONS` hitches open before the next preparation).
class HitchLog {
public:
	/// The room of a hitch's record for its run; a longer run takes the room that the pre-roll and the post-roll leave,
	/// and the hitch is recorded when the record is full.
	static constexpr std::size_t MAX_RUN_FRAMES = 60;
	/// The hitches whose time `recorded_since` counts back over.
	static constexpr std::size_t RECENT_HITCHES = 256;
	/// The most hitches that open between two calls of `prepare_spares` when it is called after every frame that
	/// records one, before the next frame (the deferred announcement: a frame closes after its draw, and a call deferred
	/// then runs before the next one's): a hitch opens only while none is open, so the next one opens only once the open
	/// one is recorded, which prepares again after that frame; but that frame may open the next hitch too (a hitch frame
	/// in the post-roll), before the preparation runs. They open in the open hitch's slot, or the next to open, and the
	/// one after it.
	static constexpr std::size_t OPENS_BETWEEN_PREPARATIONS = 2;

	/// What a frame did to the hitches.
	struct Closed {
		/// It opened a hitch (its first frame).
		bool opened = false;
		/// It recorded a hitch: the newest of `count()`.
		bool recorded = false;
	};

	explicit HitchLog(const HitchSettings &settings);
	HitchLog(const HitchLog &) = delete;
	HitchLog &operator=(const HitchLog &) = delete;

	const HitchSettings &settings() const { return settings_; }

	/// A span finished in the frame being recorded, on recording thread `thread`.
	void add_span(const ScopeSpan &span, std::uint8_t thread);
	/// Closes the frame being recorded: its parts, where they lay, one value a counter (NAN for one unread), its scopes'
	/// totals (every span, those not kept too) and its number (`HitchSummary::frame_number`).
	/// A frame that is not `judged` is kept, and is neither a hitch nor a part of the median the next is judged against.
	Closed add_frame(const logic::FrameParts &parts, const logic::FrameMarks &marks, std::span<const double> counters,
			const ScopeTotals &totals, std::int64_t frame_number, bool judged = true);

	/// Starts afresh as the recording stops: a hitch still open is recorded as it is (answered true), the pre-roll and
	/// the median are forgotten. The hitches kept stay.
	bool restart();
	/// Forgets every hitch kept; one still open goes on.
	void clear();
	/// Makes one spare record for each of the next `OPENS_BETWEEN_PREPARATIONS` slots to open (from the open hitch's, or
	/// the next to open) whose record a hitch handed out still holds, and lets go of the spares past those, so at most
	/// `OPENS_BETWEEN_PREPARATIONS` are kept: called off the frame, after hitches are handed out and after every frame
	/// that records a hitch, so a hitch that opens in such a slot takes a spare. A slot further on is prepared for at a
	/// later call, before a hitch can open in it; a record held only for the call (the array a getter is building)
	/// counts as held, and costs at most those spares.
	void prepare_spares();
	/// The spare records ready.
	std::size_t spares() const { return spares_.size(); }

	bool warmed_up() const { return detector_.warmed_up(); }
	/// As `HitchDetector::over_ms`.
	double over_ms() const { return detector_.over_ms(); }
	/// As `HitchDetector::set_limit_ms`.
	void set_limit_ms(double limit_ms) { detector_.set_limit_ms(limit_ms); }
	/// Whether a hitch is open (in its run or post-roll).
	bool is_open() const { return state_ != State::WATCHING; }
	/// The hitch that is open, whose run or post-roll still goes on, or null. Its peak moves while its run goes on.
	const Hitch *unfinished() const { return is_open() ? &slots_[next_] : nullptr; }

	/// The hitches kept, recorded; `at(0)` the oldest.
	std::size_t count() const { return count_; }
	const Hitch &at(std::size_t index) const;
	/// The hitches recorded since it was made, those no longer kept too.
	std::uint64_t recorded() const { return serial_ - (is_open() ? 1 : 0); }
	/// The hitches opened since it was made: the open hitch's serial while one is open.
	std::uint64_t opened() const { return serial_; }
	/// The hitches recorded whose peak frame started at `usec` or later, of the last `RECENT_HITCHES`.
	std::size_t recorded_since(std::int64_t usec) const;

private:
	enum class State : std::uint8_t { WATCHING, RUN, POST_ROLL };

	/// Adds the frame and its staged spans to the pre-roll, taking the other half first when this one is full; answers
	/// the spans of it the pre-roll's room dropped.
	std::uint32_t keep_pre_roll(
			const logic::FrameParts &parts, const logic::FrameMarks &marks, std::span<const double> counters);
	void open(const ScopeTotals &totals, std::int64_t frame_number, std::uint32_t dropped);
	/// A hitch's record, sized from the settings.
	std::shared_ptr<CaptureRecord> make_record() const;
	void record_open();
	/// Makes the frame just added to the open record its peak: its index, number and top scopes.
	void take_peak(const ScopeTotals &totals, std::int64_t frame_number);
	Hitch &open_hitch() { return slots_[next_]; }

	HitchSettings settings_;
	HitchDetector detector_;
	/// The two halves of the pre-roll, `current_` the one being filled.
	std::array<CaptureRecord, 2> pre_roll_;
	std::size_t current_ = 0;
	/// The spans of the frame being recorded, until it closes.
	std::vector<CapturedSpan> staged_;
	std::uint32_t staged_dropped_ = 0;

	std::vector<Hitch> slots_;
	/// Records ready for a slot whose own a holder keeps, in room made once.
	std::vector<std::shared_ptr<CaptureRecord>> spares_;
	/// The slot the next hitch opens in (the open hitch's while one is open), and the hitches recorded in the slots
	/// before it.
	std::size_t next_ = 0;
	std::size_t count_ = 0;
	State state_ = State::WATCHING;
	/// The open hitch's post-roll so far.
	std::size_t post_roll_ = 0;
	std::uint64_t serial_ = 0;
	/// The start of each recorded hitch's peak frame, in seconds.
	logic::FixedRing recent_{ RECENT_HITCHES };
};

} // namespace gubbins::capture
