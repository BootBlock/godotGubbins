#pragma once

#include <string>

namespace gubbins::pitwall {

/// The first argument with which the test program is the small program that `test_pitwall_child_process.cpp` starts.
inline const std::string CHILD_ARGUMENT = "--as-child";

int run_as_child();

} // namespace gubbins::pitwall
