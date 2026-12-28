#pragma once

#include <string>
#include <vector>

#include "core/logic/redactor.h"

namespace gubbins {

/// The machine's own names as its operating system gives them, never from the environment (which a desktop launch
/// often lacks): on Windows its NetBIOS name and its DNS host name and full name (`GetComputerNameExW`), on Linux its
/// host name (`gethostname`). Each once, in UTF-8, in that order; none where the system gives none.
std::vector<std::string> machine_host_names();

/// The value of the environment variable `name` in UTF-8, or empty.
std::string environment_value(const char *name);

/// The names that a text must not show: those of the operating system's user, from the environment and from the name of
/// the home folder, and those of the machine, with the environment's. Its folders are left empty.
logic::RedactionInputs machine_redaction_inputs();

} // namespace gubbins
