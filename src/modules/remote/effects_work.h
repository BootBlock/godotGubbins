#pragma once

#include <memory>

#include "modules/remote/logic/desk.h"
#include "modules/remote/logic/json.h"

namespace gubbins::remote {

/// The work that begins a measurement of what each visual effect of the game costs, by `arguments`. Null with the reason in
/// `refusal` where they do not fit.
std::unique_ptr<Work> effects_work(const JsonObject &arguments, Answer &refusal);

} // namespace gubbins::remote
