#pragma once

#include "modules/remote/logic/desk.h"

namespace gubbins::remote {

/// `scripts`: which of the scripts `paths` the game has loaded now, and whether their text still has the `hashes` of the
/// caller. The answer has a letter of `ScriptState` for each. It never loads a script.
Call scripts_call();

} // namespace gubbins::remote
