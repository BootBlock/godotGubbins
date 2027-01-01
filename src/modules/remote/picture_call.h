#pragma once

#include <utility>
#include <vector>

#include "modules/remote/logic/desk.h"
#include "modules/remote/logic/picture.h"

namespace gubbins::remote {

/// The call that takes a picture of the game's window (`picture`, with `max_side`), without a wait of the frame where the
/// renderer can do that.
Call picture_call();

/// The answer with a picture and the fields of `more`, or the refusal where there is none.
Answer answer_of(const PictureFile &file, std::vector<std::pair<const char *, Answer::Value>> more);

} // namespace gubbins::remote
