#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "modules/capture/logic/frame_table.h"
#include "modules/capture/logic/scope_span.h"

namespace gubbins::capture {

/// Whether the object a call worked for (`ScopeSpan::subject`) was seen as its frame ended.
enum class Sight : std::uint8_t {
	UNKNOWN, ///< No object, or one that is neither drawn nor out of the tree: it is not judged.
	SEEN,
	UNSEEN, ///< Out of the tree, hidden, out of every view of it, or freed.
};

/// Whether the result a call ended with (`ScopeSpan::result_hash`) matched the last one noted for its key.
enum class Change : std::uint8_t {
	NOT_NOTED, ///< No result, or one there was no room left to keep (`ChangeNotes::MAX_KEYS`).
	CHANGED, ///< Another result, or the first.
	UNCHANGED,
};

/// What the drain worked out for one span: its object's sight and its result's change.
struct SpanNotes {
	Sight sight = Sight::UNKNOWN;
	Change change = Change::NOT_NOTED;
};

/// One name's notes over one frame (or, summed, over a window of frames): the calls whose object was judged and those of
/// them unseen, the calls whose result was noted and those of them unchanged, and the calls that gave their elements and
/// the elements they gave.
struct NoteCounts {
	std::uint64_t judged = 0;
	std::uint64_t unseen = 0;
	std::uint64_t noted = 0;
	std::uint64_t unchanged = 0;
	std::uint64_t counted = 0;
	std::uint64_t elements = 0;

	/// Adds what the drain worked out for `span`.
	void add(const ScopeSpan &span, const SpanNotes &notes);
	NoteCounts &operator+=(const NoteCounts &other);
	NoteCounts &operator-=(const NoteCounts &other);
	bool operator==(const NoteCounts &other) const = default;
};

/// A result as `ChangeNotes` keeps it: its hash, and the frame it was last noted in.
struct NotedResult {
	std::uint32_t hash = 0;
	std::uint32_t frame = 0;
};

/// Which calls ended with the result their key had the last time it was noted, however many frames ago that was: work
/// in the physics step of a game that draws faster than it steps, or work done every few frames, is compared with its
/// own last run. A call is keyed by its name and the object it worked for, or, with no object, by its name, the kind of
/// step it ran in (physics or not) and its ordinal among the step's calls of that name with no object (the first, the
/// second, ...), so a scope that runs once a node, or a fixed number of times a step, compares each call with its own
/// last. The ordinals start again at each step (`next_step`), so a frame of several physics steps compares each with the
/// step before it.
///
/// The results are kept in one table sized once, so a frame allocates nothing. Each frame sweeps a part of it, in time
/// to `SWEPT_SLOTS` and the keys the frame added, and drops the keys of objects gone; while it is more than half full it
/// also drops those not noted for `STALE_FRAMES` frames (ordinals a scope no longer reaches, objects no longer worked
/// for). A result with no room left is not noted (`overflowed`).
class ChangeNotes {
public:
	/// The most results kept at once.
	static constexpr std::size_t MAX_KEYS = 16384;
	/// The frames after which a key not noted again may make room for others: as many as a figure's window has.
	static constexpr std::uint32_t STALE_FRAMES = 1200;
	/// The slots a frame sweeps, and those it sweeps more for each key it added, so that a game that makes and frees
	/// objects as fast as it likes has its table swept as fast.
	static constexpr std::size_t SWEPT_SLOTS = 256;
	static constexpr std::size_t SWEPT_A_KEY = 8;

	/// Starts the next step of the frame: its calls with no object are counted from the first again.
	void next_step() { ordinals_.fill(0); }
	/// Starts the next frame, and sweeps a part of the results: `is_gone(std::uint64_t subject)` says whether an object
	/// has been freed.
	template <typename IsGone>
	void next_frame(IsGone &&is_gone) {
		next_step();
		++frame_;
		const bool crowded = results_.size() * 2 > results_.capacity();
		const std::size_t slots = SWEPT_SLOTS + SWEPT_A_KEY * std::exchange(added_, std::size_t{ 0 });
		results_.sweep(slots, [&](const FrameKey &key, const NotedResult &result) {
			return (crowded && frame_ - result.frame > STALE_FRAMES) ||
					((key.second & BY_OBJECT) != 0 && is_gone(key.first));
		});
	}
	/// Forgets every result.
	void clear();
	/// Forgets the results of the name `id`, whose notes nothing reads any more.
	void forget(ScopeId id);

	/// Notes the result `result_hash` of a call of `id` for the object `subject` (0 for none), run in a physics step or
	/// not (`in_physics`), and answers whether it matched the last one of its key.
	Change note(ScopeId id, std::uint64_t subject, std::uint32_t result_hash, bool in_physics = false);

	/// The results kept.
	std::size_t size() const { return results_.size(); }
	/// Whether a result had no room since it was made.
	bool overflowed() const { return overflowed_; }

private:
	/// What a key's second part holds: the name in its low bits, whether the first part is an object (else an ordinal),
	/// and, for an ordinal, whether it is a physics step's.
	static constexpr std::uint32_t NAME_BITS = 0xFFFFU;
	static constexpr std::uint32_t BY_OBJECT = 1U << 16U;
	static constexpr std::uint32_t OF_PHYSICS = 1U << 17U;

	FrameTable<NotedResult> results_{ MAX_KEYS };
	/// Each name's calls with no object so far this step.
	std::array<std::uint32_t, SCOPE_IDS> ordinals_{};
	std::uint32_t frame_ = 0;
	/// The keys added since the last sweep.
	std::size_t added_ = 0;
	bool overflowed_ = false;
};

/// One name's notes over the last `frames` frames recorded: what the note figures read (`scope.<name>.unseen`,
/// `.unchanged`, `.elements`). Each frame's counts are kept in a ring sized once, and their sum kept exact (whole
/// numbers, so taking the oldest off never drifts).
class NoteWindow {
public:
	explicit NoteWindow(std::size_t frames) : frames_(frames < 1 ? 1 : frames) {}

	/// Adds a frame's counts, in place of the oldest once the window is full.
	void push(const NoteCounts &frame);
	void clear();

	std::size_t count() const { return count_; }
	/// The window's counts, every frame's together.
	const NoteCounts &sum() const { return sum_; }

	/// The share, in percent, of the judged calls whose object was unseen: NAN with none judged.
	double unseen_percent() const;
	/// The share, in percent, of the noted calls whose result was unchanged: NAN with none noted.
	double unchanged_percent() const;
	/// The mean elements a call that gave them: NAN with none.
	double mean_elements() const;

private:
	std::vector<NoteCounts> frames_;
	std::size_t next_ = 0;
	std::size_t count_ = 0;
	NoteCounts sum_;
};

} // namespace gubbins::capture
