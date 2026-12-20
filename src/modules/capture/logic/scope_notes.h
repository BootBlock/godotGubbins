#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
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

/// Whether the result a call ended with (`ScopeSpan::result_hash`) matched the last frame's for its key.
enum class Change : std::uint8_t {
	NOT_NOTED, ///< No result, or one the frame had no room left to note (`ChangeNotes::MAX_KEYS`).
	CHANGED, ///< Another result, or none the frame before.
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

/// Which results the calls of a frame ended with matched the frame before's, call for call. A call is keyed by its name
/// and the object it worked for, or, with no object, by its name and its ordinal among the frame's calls of that name
/// with no object (the first, the second, ...), so a scope that runs once a node, or a fixed number of times a frame,
/// compares each call with its own of the frame before. Two frames' keys are kept in two tables sized once, each emptied
/// in O(1), so a frame allocates nothing. A frame noting more than `MAX_KEYS` keys notes no more (`overflowed`).
class ChangeNotes {
public:
	/// The most keys one frame notes.
	static constexpr std::size_t MAX_KEYS = 8192;

	ChangeNotes();

	/// Starts the next frame: the results of the frame now become the frame before's.
	void next_frame();
	/// Forgets both frames.
	void clear();

	/// Notes the result `result_hash` of a call of `id` for the object `subject` (0 for none), and answers whether it
	/// matched the frame before's of its key. A key noted twice in a frame keeps its last result.
	Change note(ScopeId id, std::uint64_t subject, std::uint32_t result_hash);

	/// Whether a frame had more keys than `MAX_KEYS` since it was made.
	bool overflowed() const { return overflowed_; }

private:
	/// The tables of the frame now and the frame before, by `now_`.
	std::array<FrameTable<std::uint32_t>, 2> tables_;
	std::size_t now_ = 0;
	/// Each name's calls with no object so far this frame.
	std::array<std::uint32_t, SCOPE_IDS> ordinals_{};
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
