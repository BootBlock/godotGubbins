#pragma once

#include <memory>

#include "modules/remote/logic/desk.h"
#include "modules/remote/logic/json.h"

namespace gubbins::remote {

/// The work that gives the running game the scripts and shaders that changed on the disk, for a while. Null with the
/// reason in `refusal` where the arguments do not fit.
std::unique_ptr<Work> reload_work(const JsonObject &arguments, Answer &refusal);

} // namespace gubbins::remote
