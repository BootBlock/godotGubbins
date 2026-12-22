#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "modules/advisor/logic/static_read.h"

namespace gubbins::advisor {

/// What must be proven of a thing in the text before a mark counts it.
enum class Condition : std::uint32_t {
	/// The hot path itself runs it: it is in no lambda, which runs when something calls it.
	RUNS = 1U << 0U,
	/// It is a mention of a variable that this script declares, in the block it is declared in, with no type.
	UNTYPED = 1U << 1U,
	/// It makes or grows a container that no declaration, parameter or result gives a type.
	PLAIN = 1U << 2U,
	/// One of its operands is known for text.
	TEXT = 1U << 3U,
	/// One of its operands is known for a number, a vector or the like, so it joins no texts and no lists.
	NUMBERS = 1U << 4U,
	/// The class that it is made on is known, and has it from the engine.
	OF_ENGINE = 1U << 5U,
	/// It makes an object: a `new` of a class that this script shows, or the engine's `instantiate` or `duplicate`.
	MAKES_OBJECT = 1U << 6U,
	/// Both loops run over one variable of this script that is known for a container, by itself.
	SAME_LIST = 1U << 7U,
	/// Nothing between the two loops gives that variable another value.
	KEEPS_LIST = 1U << 8U,
	/// The inner loop runs whole for each element of the outer one: it is in no block but a `for`, and none of the
	/// loops ends early or skips.
	RUNS_WHOLE = 1U << 9U,
	/// It works on another element each time that its loop goes round: the loop's own variable says which.
	BY_ELEMENT = 1U << 10U,
	/// The object that it is made on is a node.
	OF_NODE = 1U << 11U,
	/// It writes a variable of the script's own class that is not shared: its name starts with `_`, and it has no `set`,
	/// no `get` and no `static`. It writes the whole of it, an element of it, or a part of a value.
	OWN_VARIABLE = 1U << 12U,
	/// The engine calls its function once a frame, nothing in the script calls or stops that, and nothing in the
	/// function leaves it out.
	EACH_FRAME = 1U << 13U,
	/// It adds the frame's delta times what never changes.
	STEADY_RATE = 1U << 14U,
	/// Nothing else in the script may write what it writes, once its setup has run.
	ONLY_WRITER = 1U << 15U,
	/// What it writes is worked out from values that such steps make, and from what never changes.
	FROM_TIME = 1U << 16U,
};

using Conditions = std::uint32_t;

/// The set of `condition` where `proven`, else none.
constexpr Conditions when(Condition condition, bool proven = true) {
	return proven ? static_cast<Conditions>(condition) : 0U;
}

/// The conditions that each mark needs, in the enum's order: a thing is counted only where every one is proven. This is
/// the one place that says so. 0 is for a mark that works the other way: it counts what may be, so that only its 0 says
/// something, and that no more than "nothing found in this script".
inline constexpr std::array<Conditions, MARK_COUNT> MARK_NEEDS{
	when(Condition::RUNS) | when(Condition::UNTYPED), // UNTYPED_IN_LOOP
	when(Condition::RUNS) | when(Condition::PLAIN), // VARIANT_CONTAINERS
	when(Condition::RUNS) | when(Condition::TEXT), // STRING_BUILDING
	when(Condition::RUNS) | when(Condition::OF_ENGINE), // ENGINE_CALLS_IN_LOOP
	0U, // POSSIBLE_ENGINE_CALLS_IN_LOOP
	when(Condition::RUNS) | when(Condition::OF_ENGINE), // ENGINE_CALL_SHARE
	when(Condition::RUNS) | when(Condition::OF_ENGINE), // NODE_LOOKUPS
	when(Condition::RUNS) | when(Condition::SAME_LIST) | when(Condition::KEEPS_LIST) |
			when(Condition::RUNS_WHOLE), // NESTED_SAME
	when(Condition::RUNS) | when(Condition::OWN_VARIABLE) | when(Condition::EACH_FRAME) |
			when(Condition::STEADY_RATE) | when(Condition::ONLY_WRITER), // TIME_STEPPED
	when(Condition::RUNS) | when(Condition::NUMBERS), // ARITHMETIC_SHARE
	when(Condition::RUNS), // BRANCH_SHARE
	when(Condition::RUNS) | when(Condition::OF_ENGINE) | when(Condition::BY_ELEMENT), // PIXEL_LOOP
	when(Condition::RUNS) | when(Condition::OF_ENGINE) | when(Condition::BY_ELEMENT), // INSTANCE_WRITES
	0U, // CPU_READS_RESULT
	when(Condition::RUNS) | when(Condition::MAKES_OBJECT), // ALLOCATIONS_IN_LOOP
	when(Condition::RUNS) | when(Condition::OF_ENGINE) | when(Condition::OF_NODE) |
			when(Condition::BY_ELEMENT), // NODE_PER_ELEMENT
	0U, // UNREAD_CALLS
	0U, // PUBLIC_RESULTS
	0U, // LOOPS
	0U, // RECURSIVE_FUNCTIONS
	when(Condition::RUNS) | when(Condition::OF_ENGINE) | when(Condition::BY_ELEMENT) |
			when(Condition::FROM_TIME), // TIME_PLACED
};
static_assert(MARK_NEEDS.back() != 0U);

/// Whether `proven` holds every condition that `mark` needs.
constexpr bool is_proven(Mark mark, Conditions proven) {
	return (MARK_NEEDS[static_cast<std::size_t>(mark)] & ~proven) == 0U;
}

} // namespace gubbins::advisor
