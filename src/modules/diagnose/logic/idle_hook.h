#pragma once

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

#include "core/logic/gdscript_reader.h"

namespace gubbins::diagnose {

/// The functions of a script that the engine calls each frame and each physics step.
inline constexpr std::array<std::string_view, 2> HOOKS{ "_process", "_physics_process" };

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
/// read it runs no code, and no parameter hides it. Any other statement, an `else`, or a condition of more than the flag, and it is left out. What
/// a message is made from is not looked at: with the flag off, nothing makes it.
std::vector<LogHook> log_hooks(const logic::ScriptText &text);

/// Whether the script `text` itself, and no class inside it, declares the function `name`. True for a text that is not
/// complete, which can hide one: what a base script declares then stays unknown.
bool may_declare(const logic::ScriptText &text, std::string_view name);

} // namespace gubbins::diagnose
