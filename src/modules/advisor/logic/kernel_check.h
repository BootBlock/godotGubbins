#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "modules/advisor/logic/gdscript_reader.h"
#include "modules/advisor/logic/static_read.h"
#include "modules/advisor/logic/type_probe.h"

namespace gubbins::advisor {

/// Where a hot path can run instead of the main thread, once its work is proven to allow it.
enum class Kernel : std::uint8_t {
	/// Its turns depend on nothing but what was there before the loop, so any number of threads can share them.
	WORKER,
	/// And what it makes is only given to the drawing, so the graphics card can make it.
	COMPUTE,
	/// And each value of an instance comes from its number and from values that all instances share.
	VERTEX,
	/// Each pixel of an image that is only drawn comes from its place and from values that all pixels share.
	FRAGMENT,
	COUNT,
};

inline constexpr std::size_t KERNEL_COUNT = static_cast<std::size_t>(Kernel::COUNT);

/// What was proven of a hot path.
struct KernelProof {
	std::array<bool, KERNEL_COUNT> holds{};
	/// The first line that stopped the proof, or 0 where none did.
	std::uint32_t line = 0;
	/// Whether nothing but types that are not known stopped it.
	bool lacks_types = false;
	/// Whether it reads or writes variables of the object, which must keep still while other threads use them.
	bool uses_members = false;
	/// Whether it calls a function of the script that a script which extends it could replace.
	bool calls_replaceable = false;

	bool operator[](Kernel kernel) const { return holds[static_cast<std::size_t>(kernel)]; }
};

/// Proves what kernel the hot path on `lines` of the script `text` is. It accepts a statement or an expression only
/// where it is of a kind whose effect is known, on operands whose types the engine reported (`types`). All else ends the
/// proof, so what this does not know costs advice and never makes wrong advice.
///
/// The path has one outermost loop, a `for` over a count that starts at 0 or later. In it are only locals, `if`,
/// `while`, more loops, and writes to elements of packed arrays. A turn may write and read only its own elements of
/// every array that may be the same one: packed arrays go by reference, so that is each array of the written type which
/// this function does not make itself. Its own elements are `out[i]`, or `out[i * 12 + 3]` for a fixed 12.
///
/// The first call asks `types` for the operands. Once their answers are heard, a second call gives the proof. Until then
/// every kernel is false, and `lacks_types` says whether the answers could change that.
KernelProof check_kernel(const ScriptText &text, LineRange lines, TypeProbe &types);

} // namespace gubbins::advisor
