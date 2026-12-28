#pragma once

#include "modules/remote/logic/desk.h"

namespace gubbins::remote {

/// The call that takes a picture of the game's window (`picture`, with `max_side`), without a wait of the frame where the
/// renderer can do that.
Call picture_call();

} // namespace gubbins::remote
