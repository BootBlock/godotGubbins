#pragma once

#include <godot_cpp/variant/string.hpp>

#include "modules/diagnose/gubbins_diagnosis.h"
#include "modules/diagnose/gubbins_finding.h"

namespace gubbins::guide {

/// The form in which an agent tells whether the prompt of `finding`, one of `diagnosis`, was right, in Markdown, with what
/// the suite knows filled in. For a rule of the suite it names nothing of the project, because a verdict can go to a public
/// list of issues. The id and the figures of a project's own rule can name parts of the project, so its form says that
/// it stays there. It is in English whatever the host's language is, because its reader is the suite's own project.
godot::String verdict_form(const GubbinsFinding &finding, const GubbinsDiagnosis &diagnosis);

} // namespace gubbins::guide
