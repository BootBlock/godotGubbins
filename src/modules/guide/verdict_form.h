#pragma once

#include <godot_cpp/variant/string.hpp>

#include "core/gubbins_host.h"
#include "modules/diagnose/gubbins_finding.h"

namespace gubbins::guide {

/// The form in which an agent tells whether the prompt of `finding` was right, in Markdown, with what the suite knows
/// filled in. It names no scene, node, script or place of the project, because a verdict can go to a public list of
/// issues. It is in English whatever the host's language is, because its reader is the suite's own project.
godot::String verdict_form(const GubbinsFinding &finding, const GubbinsHost &host);

} // namespace gubbins::guide
