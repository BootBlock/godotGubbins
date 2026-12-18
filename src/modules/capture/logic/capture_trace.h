#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "modules/capture/logic/capture_names.h"
#include "modules/capture/logic/capture_record.h"

namespace gubbins::capture {

/// The trace's one process, and the thread its frames are drawn on; a recording thread `t` (0 the main thread) is
/// `TRACE_FIRST_THREAD + t`.
inline constexpr std::int64_t TRACE_PROCESS = 1;
inline constexpr std::int64_t TRACE_FRAMES_THREAD = 1;
inline constexpr std::int64_t TRACE_FIRST_THREAD = 2;

/// The capture as a Chrome trace (the Trace Event Format's JSON object form), which Perfetto and chrome://tracing open:
/// `traceEvents`, `displayTimeUnit` (`ms`) and `otherData` (`summary_json`, a JSON object). The events, every time in
/// microseconds from the capture's origin:
///
/// - `M` metadata first: the process's name, and each thread's name and sort order (`Frames`, then each recording
///   thread its spans ran on, the main thread first).
/// - `X` complete events (`ts`, `dur`): on the `Frames` thread, each frame (`Frame`, its index in `args.frame`) and
///   within it its `Process`, `Draw` and `Physics` (a part the frame did not have is left out); on each recording
///   thread, each scope span (its name, `cat` `scope`, its depth in `args.depth`).
/// - `C` counter events: each counter's value at each frame's start (its figure id, `args.value`; an unread value
///   left out).
///
/// After the metadata, events are sorted by `ts`; at one `ts`, the longer `X` event first (so an enclosing event comes
/// before what it encloses), then counters. On one thread an `X` event inside another ends no later than it.
std::string capture_trace(const CaptureRecord &record, const CaptureNames &names, std::string_view summary_json);

} // namespace gubbins::capture
