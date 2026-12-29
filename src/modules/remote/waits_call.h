#pragma once

#include "modules/remote/logic/desk.h"

namespace gubbins::remote {

/// The request `waits`: which signals of nodes, of the scene tree and of its tweens an `await` of a script waits for now.
/// It walks the whole tree, a part in each frame. The engine lists no waits, so each is seen by the connection that it
/// made, and a script of its own first proves that this engine still shows one so.
Call waits_call();

} // namespace gubbins::remote
