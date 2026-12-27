#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/gpu_pass_track.h"
#include "core/logic/frame_split.h"
#include "modules/capture/logic/scope_span.h"

namespace gubbins::capture {

/// A frame a capture recorded: its parts, where they lay in time, and its spans' place among the capture's.
struct CapturedFrame {
	logic::FrameParts parts;
	logic::FrameMarks marks;
	/// Its spans: `span_count` of them from `first_span`.
	std::uint32_t first_span = 0;
	std::uint32_t span_count = 0;
};

/// A span a capture recorded, with the thread it ran on (its place among the recording's threads; 0 is the main
/// thread's).
struct CapturedSpan {
	ScopeSpan span;
	std::uint8_t thread = 0;
};

/// A frame whose passes the GPU timed: when the render thread began to write it, and its spans' place among the
/// capture's GPU spans.
struct CapturedGpuFrame {
	std::int64_t written_usec = 0;
	std::uint32_t first_span = 0;
	std::uint32_t span_count = 0;
};

/// Why a capture's recording ended.
enum class CaptureEnd : std::uint8_t {
	RECORDING, ///< It has not: it records still.
	ASKED, ///< It was stopped.
	FRAMES_FULL, ///< It holds its most frames.
	SPANS_FULL, ///< A frame's spans would have passed its most spans: that frame is not kept.
};

/// What one capture recorded, held in storage sized as it starts and never grown: each frame's parts and counters,
/// and every scope span finished in it. A frame is kept whole or not at all, so every frame it holds has all its
/// spans; once full it ends itself, and says why (`ended`).
class CaptureRecord {
public:
	/// A record of at most `max_frames` frames (at least one) and `max_spans` spans (at least one), each frame with
	/// `counters` counters.
	CaptureRecord(std::size_t max_frames, std::size_t max_spans, std::size_t counters);

	/// Adds a span finished in the frame being recorded, on thread `thread`. False, with nothing added, once it has
	/// ended or when its spans are full: the frame is then not kept and the record ends at its close (`SPANS_FULL`).
	bool add_span(const ScopeSpan &span, std::uint8_t thread);
	/// Closes the frame being recorded with its parts, where they lay, and one value a counter (NAN for one unread).
	/// Answers whether the record goes on: false once it has ended, or when this frame filled it (`FRAMES_FULL`, the
	/// frame kept) or its spans overflowed (`SPANS_FULL`, the frame and its spans not kept).
	bool add_frame(const logic::FrameParts &parts, const logic::FrameMarks &marks, std::span<const double> counters);
	/// Sets aside room for the GPU's passes: at most `max_spans` spans of them, apart from the scopes' own.
	void reserve_gpu();
	/// Adds the passes of a frame that the render thread began to write at `written_usec`. False, with nothing added,
	/// once it has ended, or where they do not fit (the frame then counts in `gpu_frames_dropped`): the capture goes on.
	bool add_gpu_frame(std::int64_t written_usec, std::span<const GpuPassSpan> spans);
	/// Gives the names that the GPU spans number.
	void set_gpu_names(std::vector<std::string> names) { gpu_names_ = std::move(names); }
	/// Ends the record as `why` (nothing where it has ended already); the spans of a frame not closed are not kept.
	void end(CaptureEnd why);
	/// Forgets every frame and span and records afresh in the same storage, its most frames and spans unchanged.
	void restart();

	CaptureEnd ended() const { return ended_; }
	std::size_t max_frames() const { return max_frames_; }
	std::size_t max_spans() const { return max_spans_; }
	std::size_t counter_count() const { return counter_count_; }

	std::span<const CapturedFrame> frames() const { return frames_; }
	std::span<const CapturedSpan> spans() const { return spans_; }
	/// The spans of `frame`.
	std::span<const CapturedSpan> spans_of(const CapturedFrame &frame) const {
		return std::span<const CapturedSpan>(spans_).subspan(frame.first_span, frame.span_count);
	}
	/// The counters of the frame at `index`, one a counter.
	std::span<const double> counters_of(std::size_t index) const {
		return std::span<const double>(counters_).subspan(index * counter_count_, counter_count_);
	}
	std::span<const CapturedGpuFrame> gpu_frames() const { return gpu_frames_; }
	std::span<const GpuPassSpan> gpu_spans() const { return gpu_spans_; }
	std::span<const GpuPassSpan> gpu_spans_of(const CapturedGpuFrame &frame) const {
		return std::span<const GpuPassSpan>(gpu_spans_).subspan(frame.first_span, frame.span_count);
	}
	const std::vector<std::string> &gpu_names() const { return gpu_names_; }
	std::uint64_t gpu_frames_dropped() const { return gpu_dropped_; }
	/// One bit a thread its kept spans ran on (bit 0 the main thread's).
	std::uint64_t threads() const { return threads_; }

	/// Every scope name its kept spans have, by id, smallest first.
	std::vector<ScopeId> scope_ids() const;

	/// The earliest time it holds, in microseconds: its first frame's start, or a span's that started before it. An
	/// export's times count from it. 0 for an empty record.
	std::int64_t origin_usec() const;

private:
	std::size_t max_frames_;
	std::size_t max_spans_;
	std::size_t counter_count_;
	std::vector<CapturedFrame> frames_;
	std::vector<CapturedSpan> spans_;
	std::vector<double> counters_;
	std::vector<CapturedGpuFrame> gpu_frames_;
	std::vector<GpuPassSpan> gpu_spans_;
	std::vector<std::string> gpu_names_;
	std::uint64_t gpu_dropped_ = 0;
	/// Where the frame being recorded's spans start.
	std::size_t open_frame_spans_ = 0;
	std::uint64_t threads_ = 0;
	/// Whether a span of the frame being recorded was refused.
	bool spans_overflowed_ = false;
	CaptureEnd ended_ = CaptureEnd::RECORDING;
};

/// The text of `why`: `recording`, `asked`, `frames_full` or `spans_full`.
const char *capture_end_name(CaptureEnd why);

} // namespace gubbins::capture
