#pragma once

#include <string>
#include <string_view>

#include "modules/capture/logic/capture_names.h"
#include "modules/capture/logic/capture_record.h"

namespace gubbins::capture {

/// The headings of the CSV's fixed columns, in order: PresentMon's own names where the meaning matches exactly, the
/// suite's for the rest.
inline constexpr std::string_view CSV_FRAME = "Frame";
inline constexpr std::string_view CSV_TIME = "TimeInSeconds";
inline constexpr std::string_view CSV_FRAME_MS = "MsBetweenPresents";
inline constexpr std::string_view CSV_WORK_MS = "MsCPUBusy";
inline constexpr std::string_view CSV_PHYSICS_MS = "MsPhysics";
inline constexpr std::string_view CSV_PROCESS_MS = "MsProcess";
inline constexpr std::string_view CSV_DRAW_MS = "MsDraw";
/// The prefix of a scope's columns: `Scope:<name>` (its time a frame, ms) and `Scope:<name>:Calls`.
inline constexpr std::string_view CSV_SCOPE_PREFIX = "Scope:";
inline constexpr std::string_view CSV_CALLS_SUFFIX = ":Calls";

/// The capture as CSV, PresentMon-style: one row a frame, oldest first. `Frame` (from 0), `TimeInSeconds` (the
/// frame's start, from the capture's origin, 6 places), `MsBetweenPresents` (the frame, from one process mark to the
/// next), `MsCPUBusy` (the frame's work: physics, process and draw), `MsPhysics`, `MsProcess` and `MsDraw` (3 places),
/// then one column a counter (headed by its figure id, in its fewest digits; empty where unread), then for each scope
/// name the capture has, by id, `Scope:<name>` (its time in the frame, every thread together, 3 places; a scope nested
/// in one of its own name is not counted twice) and `Scope:<name>:Calls`. A heading with a comma or a quote is quoted.
std::string capture_csv(const CaptureRecord &record, const CaptureNames &names);

} // namespace gubbins::capture
