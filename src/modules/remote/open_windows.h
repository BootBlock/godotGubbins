#pragma once

#include "core/logic/redactor.h"

namespace gubbins::remote {

/// Adds a line for each window that the game has open beside its main one: its class, title, text and path, and whether
/// the rest of the game takes no input until it is closed. A menu or a tooltip is not told. The main thread's. It asks
/// the engine for its open windows and walks no tree.
void add_open_windows(logic::TextEntries &lines);

} // namespace gubbins::remote
