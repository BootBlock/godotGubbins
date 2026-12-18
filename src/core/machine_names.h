#pragma once

#include <string>
#include <vector>

namespace gubbins {

/// The machine's own names as its operating system gives them, never from the environment (which a desktop launch
/// often lacks): on Windows its NetBIOS name and its DNS host name and full name (`GetComputerNameExW`), on Linux its
/// host name (`gethostname`). Each once, in UTF-8, in that order; none where the system gives none.
std::vector<std::string> machine_host_names();

} // namespace gubbins
