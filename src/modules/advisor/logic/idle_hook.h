#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "modules/advisor/logic/gdscript_reader.h"

namespace gubbins::advisor {

/// A function that the engine calls each frame or each physics step, and that does nothing but print while a variable
/// of the script allows it. While the variable does not, every call is for nothing.
struct LogHook {
	/// `_process` or `_physics_process`, and its line.
	std::string_view function;
	std::uint32_t line = 0;
	/// The variable, and the value that it has while the function prints.
	std::string_view flag;
	bool prints_when = true;
};

/// The hooks of the script `text` that only print, one for each such function.
///
/// It gives one only where the whole function is proven to be that: `if flag:` around calls that print and nothing else,
/// or `if not flag: return` before them. The flag is a plain variable of the script, with no `set` and no `get`, so to
/// read it runs no code. Any other statement, an `else`, or a condition of more than the flag, and it is left out. What
/// a message is made from is not looked at: with the flag off, nothing makes it.
std::vector<LogHook> log_hooks(const ScriptText &text);

} // namespace gubbins::advisor
