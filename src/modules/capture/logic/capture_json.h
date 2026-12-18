#pragma once

#include <string>
#include <string_view>

#include "modules/capture/logic/capture_names.h"
#include "modules/capture/logic/capture_record.h"

namespace gubbins::capture {

/// The capture as JSON: `summary` (`summary_json`, a JSON object: where it ran and how it ended), `counters` (each
/// counter's figure id, in order), `scopes` (each scope name the capture has, by id), and `frames`, one object a frame,
/// oldest first: `frame` (from 0), `time_s` (its start from the capture's origin), `frame_ms`, `work_ms`,
/// `physics_ms`, `process_ms`, `draw_ms`, `counters` (by figure id; null where unread) and `scopes` (each name the
/// frame had: `ms`, its time every thread together, and `calls`).
std::string capture_json(const CaptureRecord &record, const CaptureNames &names, std::string_view summary_json);

} // namespace gubbins::capture
