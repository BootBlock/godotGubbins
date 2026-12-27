#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "modules/gpu_passes/logic/pass_grammar.h"

namespace gubbins::gpu_passes {

/// A timestamp's name, as `PassTable::intern` numbers it.
using MarkId = std::uint32_t;
/// A pass, or a level that holds passes, as `PassTable` numbers it.
using PassId = std::uint32_t;
inline constexpr PassId NO_PASS = static_cast<PassId>(-1);
/// The mark the engine opens a frame with while the renderer marks its own passes, and only then.
inline constexpr const char *FRAME_BEGIN = "Frame Begin";

/// One timestamp of a frame: its name, and the GPU's clock at it in nanoseconds.
struct Mark {
	MarkId name = 0;
	std::uint64_t gpu_nsec = 0;
};

/// A pass or a level above passes. Its id never changes, so what is kept of a pass is kept by its id.
struct Pass {
	/// The level above it, or `NO_PASS`.
	PassId parent = NO_PASS;
	std::string name;
	/// Whether it is one of the renderer's own (a point or a group of points) rather than a pair of marks.
	bool renderer = false;
	/// Whether marks time it itself, rather than only the passes under it.
	bool timed = false;
};

/// What one frame's marks say of a pass.
struct PassTime {
	/// Whether any mark of the frame named it, or a pass under it.
	bool seen = false;
	/// Whether its time is known: every start had its end, and no time ran backwards.
	bool known = false;
	/// The GPU time it covers: the union of its spans and of those of the passes under it, so time that two of them
	/// share counts once.
	std::uint64_t nsec = 0;
	/// Of a renderer's pass, the time outside every pair of marks; of any other, the same as `nsec`.
	std::uint64_t own_nsec = 0;
	/// Whether `own_nsec` is known: a pair that never ends hides which part of a renderer's pass is its own.
	bool own_known = false;
};

/// One run of a pass, or of a group of the renderer's, on the GPU's clock.
struct PassSpan {
	PassId pass = NO_PASS;
	std::uint64_t begin_nsec = 0;
	std::uint64_t end_nsec = 0;
};

/// Reads the timestamps of one frame after another into the time of each pass. A pass is a pair of marks, or one of the
/// renderer's points, which lasts until the next point, group or viewport edge; a pair inside a point does not end it.
///
/// The marks are read in the order they were written. Once every name has been seen, a frame allocates nothing.
class PassTable {
public:
	explicit PassTable(PassGrammar grammar = {}) : grammar_(std::move(grammar)) {}

	/// The number of `name`, read by the grammar the first time.
	MarkId intern(std::string_view name);

	/// Reads a frame's marks: `times` answers for it from then on.
	void read(std::span<const Mark> marks);

	/// Keeps each run of each pass too (`spans`), for a reader that draws them.
	void keep_spans() { keeps_spans_ = true; }
	/// The runs of the last frame read, in the order they ended: those whose start and end were both marked, on a clock
	/// that did not run backwards.
	const std::vector<PassSpan> &spans() const { return spans_; }

	/// Every pass seen so far, by its id.
	const std::vector<Pass> &passes() const { return passes_; }
	/// What the last frame read says of each pass, by its id.
	const std::vector<PassTime> &times() const { return times_; }
	/// The last frame's time from its first mark to its last; nothing with fewer than two marks or a clock that ran
	/// backwards.
	std::optional<std::uint64_t> frame_nsec() const { return frame_nsec_; }
	/// Whether the last frame held the renderer's own marks; without them its passes are unknown, not free.
	bool has_renderer_marks() const { return renderer_marks_; }
	/// The pass's levels from the outermost, parted by `/`.
	std::string path_of(PassId pass) const;

private:
	struct Name {
		MarkKind kind = MarkKind::EDGE;
		/// A pair's pass; a renderer's name depends on the group it is met in (`renderer_pass`).
		PassId pass = NO_PASS;
		std::string text;
		bool frame_begin = false;
	};
	/// What is open of a pass while a frame is read.
	struct Open {
		/// Its own pairs open now.
		std::uint32_t pairs = 0;
		/// The pairs open now of it and of every pass under it.
		std::uint32_t covers = 0;
		std::uint64_t since = 0;
		/// Since when its own pairs have been open.
		std::uint64_t own_since = 0;
	};
	struct Group {
		PassId pass = NO_PASS;
		std::uint64_t since = 0;
	};

	PassId pass_under(PassId parent, std::string_view name, bool renderer);
	PassId renderer_pass(MarkId name);
	void begin_pair(PassId pass, std::uint64_t now);
	void end_pair(PassId pass, std::uint64_t now);
	/// Starts `pass` as the point open now, which `end_point` ends.
	void begin_point(PassId pass, std::uint64_t now);
	void end_point(std::uint64_t now);
	/// The time any pair has covered in this frame up to `now`.
	std::uint64_t paired_until(std::uint64_t now) const;
	/// Closes the group named `text` and every group left open inside it; nothing where none is open.
	void close_group(const std::string &text, std::uint64_t now);
	void keep_span(PassId pass, std::uint64_t begin, std::uint64_t end);
	/// Marks `pass` and every level above it seen, and unknown where `known` is false.
	void see(PassId pass, bool known);

	PassGrammar grammar_;
	std::map<std::string, MarkId, std::less<>> ids_;
	std::vector<Name> names_;
	std::vector<Pass> passes_;
	/// Each pass by the level above it and its name.
	std::map<std::pair<PassId, std::string>, PassId, std::less<>> places_;
	/// Each renderer's pass by the group it is met in and its mark's name, so a frame builds no text.
	std::map<std::pair<PassId, MarkId>, PassId> renderer_passes_;
	std::vector<PassTime> times_;
	std::vector<Open> open_;
	/// The groups open now, outermost first.
	std::vector<Group> groups_;
	bool keeps_spans_ = false;
	std::vector<PassSpan> spans_;
	PassId point_ = NO_PASS;
	std::uint64_t point_since_ = 0;
	/// What `paired_until` gave as the open point began.
	std::uint64_t point_paired_ = 0;
	/// The pairs open now, of any pass, and since when; and the time closed ones covered.
	std::uint32_t any_pairs_ = 0;
	std::uint64_t any_since_ = 0;
	std::uint64_t any_nsec_ = 0;
	std::optional<std::uint64_t> frame_nsec_;
	bool renderer_marks_ = false;
};

} // namespace gubbins::gpu_passes
