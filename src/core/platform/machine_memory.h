#pragma once

#include "core/logic/memory_reading.h"

/// The machine's memory now, from the system itself: one file a platform. It needs no engine and nothing else of this
/// library but `core/logic/memory_reading` and `core/logic/keyed_lines`, so another program can take these files as they
/// are.
namespace gubbins::machine_memory {

/// A system call, on any thread. Every figure is unknown where the system gives none.
logic::MemoryReading read();

} // namespace gubbins::machine_memory
