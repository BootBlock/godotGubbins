#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gubbins::advisor {

/// Lines of a script, both ends included, from 1.
struct LineRange {
	std::uint32_t first = 1;
	std::uint32_t last = 0;

	bool contains(std::uint32_t line) const { return line >= first && line <= last; }
};

/// What a static read counts over a hot path: the one list of the `static.*` metrics (`mark_name`). Each is a plain
/// count of the text, so a person gets the same number by hand.
///
/// A mark that an advice rests on counts only what is proven: `MARK_NEEDS` (mark_proof.h) lists the conditions of
/// each, and a thing that misses one is not counted, though it may be there. `POSSIBLE_ENGINE_CALLS_IN_LOOP`,
/// `CPU_READS_RESULT`, `UNREAD_CALLS`, `PUBLIC_RESULTS`, `LOOPS` and `RECURSIVE_FUNCTIONS` work the other way: they
/// count what may be, so that a 0 says "nothing found in this script". It never says that there is nothing: another
/// script, and another name of the same list or object, are not followed.
///
/// The words the definitions use:
///
/// - **In a loop**: inside a `for` or `while` block of the same function, whether or not the hot path holds the loop's
///   own line. A `while`'s condition is in its loop; a `for`'s line is not. A function that the hot path calls from a
///   loop is in a loop as a whole.
/// - **In a lambda**: the code of a lambda runs when something calls it, which the hot path may never do. So only the
///   marks that count what may be count it.
/// - **A variable**: a member, a parameter, a local or a loop variable declared in this script. One is **untyped** when
///   its declaration names no type and infers none (`var x`, `var x = 1`, a parameter `x`), or names `Variant`; a loop
///   variable, when it has no type and runs over an untyped variable or a plain container. A **plain container** is a
///   variable that is an `Array` or a `Dictionary` with no element type, named or shown by a value of `[]` or `{}`.
/// - **What a call is made on**: the script itself for `f()` and `self.f()`; a class of the engine
///   (`PhysicsServer3D.f()`); or an object, whose class is **known** where its type is declared (`var a: Node`,
///   `Array[Node]`, `-> Node`), inferred (`:=`, a loop variable, a constant) or given by a property or a method of the
///   engine (`mesh_instance.multimesh`, `get_viewport()`). A path is a `Node`. A class is the engine's, an inner class
///   of this script, or another script's, of which this one shows nothing. The class of the script itself is what it
///   extends: another script's where that is not a class of the engine.
/// - **A value**: a number, a string, a vector, a container and every other thing that is no object, known as a class
///   is: by its type, by what gives it (a constructor, a maths function, a property of the engine) or by an operator.
/// - **An engine call**: a call of a method on a class that is known and that has the method from the engine: the one
///   that the script extends for a call on the script itself (which does not declare it), a class of the engine, or an
///   object's. `$Path` and `%Name` are engine calls, and so is an assignment to a `MultiMesh`'s `buffer` or to another
///   object's **transform property**, where the object's known class has it.
/// - **What may be an engine call**: a call of a method of an engine's name on anything else that is no value, such an
///   assignment, a method of a value that reaches an object (`button.pressed.connect()`), and any other read or write of
///   a property of an object (`enemy.health`), or of a name that the script does not declare. A constant of the engine
///   and the script's own enumerations are none.
///   A transform property is `position`, `rotation`, `rotation_degrees`, `scale` and `transform`, each with or without
///   `global_`, `quaternion`, `visible`, `modulate` or `self_modulate`, less any that the script declares as a variable
///   of its own.
/// - **An unread call**: a call whose body may be code that this script does not show. It is each call that is no engine
///   call, no global function (`sqrt()`), no constructor of a value (`Vector3()`), no method of a value (`length()`) and
///   no function of the script or of an inner class that the object is known to be of. So is each one that runs what its
///   name does not say, whatever it is made on: `call()`, `call_group()`, `emit()` and their like, and a container's
///   `map()`, `filter()`, `sort_custom()` and their like. So are `super()`, a `new()` of a class whose `_init` is not
///   shown, and a read or a write of a variable of the script that has a `set` or a `get`.
/// - **An operation**: an engine call, or what may be one; any other call; an operator between two operands
///   (`+ - * / % **`, the bitwise ones and their assignment forms) or a call of a global maths function; or a branch.
///   An operator is **arithmetic** where it can join no texts and no lists: any but `+` and `%`, a `+` with an operand
///   that is known for a number or a vector, and a `%` with one on its left.
///   The three shares are of the operations in a loop where the hot path has any there, else of all its operations.
///
/// Nothing between the brackets of a `GubbinsScope` call counts, nor does a function's own `func` line, nor code
/// outside a function.
enum class Mark : std::uint8_t {
	/// Mentions of an untyped variable in a loop, its declaration there included.
	UNTYPED_IN_LOOP,
	/// Plain containers built or grown: each array or dictionary literal and each `Array()` or `Dictionary()` that is
	/// the whole value given to a variable of the script with no element type or to an element of one, a whole argument
	/// of a global function, of a constructor or of a value's method, the result of a function that gives no typed one,
	/// or in another literal; and each `append`, `append_array`, `push_back`, `push_front`, `insert`, `merge` or `resize`
	/// called on a plain container by its name. One anywhere else may be given a type, and a constant's is built once.
	VARIANT_CONTAINERS,
	/// Text built: each `%` after a string literal, each `+` beside one, each `+=` of one or to a `String` variable,
	/// each `str()`, and each call on a value of `format`, `join`, `num`, `num_int64`, `pad_decimals`, `pad_zeros`,
	/// `path_join` or `repeat`.
	STRING_BUILDING,
	/// Engine calls in a loop: those that the script shows to be, so there may be more.
	ENGINE_CALLS_IN_LOOP,
	/// What may be an engine call in a loop, beside those: with none of either, the loops make no engine call.
	POSSIBLE_ENGINE_CALLS_IN_LOOP,
	/// Engine calls, as a percentage of the operations; NAN with no operation. What only may be one is not among them,
	/// so the share never says more than the script shows.
	ENGINE_CALL_SHARE,
	/// Look-ups of nodes in the tree: each `$Path` and `%Name`, and each engine call of `get_node`, `get_node_or_null`,
	/// `find_child`, `find_children`, `find_parent`, `get_nodes_in_group` or `get_first_node_in_group`.
	NODE_LOOKUPS,
	/// `for` loops over what an enclosing `for` loop of the same function already runs over: one variable of the script
	/// that is known for a container, by itself, once `range()`, `len()`, `.size()`, `.keys()`, `.values()`, `self.` and a
	/// final `- 1` are taken away. A `range` may start at a number, or at the enclosing loop's variable or past it, and
	/// has no step. Nothing in the enclosing loop gives the variable another value, and no call in it may. The inner loop
	/// runs whole for each element: it is in no block but a `for`, neither loop has a `break`, a `return` or an `await`,
	/// and the enclosing one has no `continue`. A loop up to a number is a grid's, and does not count, nor does a loop
	/// in a function that the enclosing loop calls. The nearest eight loops are looked at.
	NESTED_SAME,
	/// Statements that step a variable of the script by the frame's time, so that its value is a function of the time:
	/// `x += amount`, `x -= amount`, `x = x + amount`, `x = x - amount`, or either of the last two wrapped
	/// (`x = fmod(x + amount, 1.0)`, or `fposmod`, `wrap`, `wrapf`). All of these are proven:
	///
	/// - `x` is a member of the class, by itself, an element of it by an index that never changes for the same turn of
	///   its loops, or a part of a value. Its name starts with `_`, so other scripts leave it alone, and it has no `set`, no
	///   `get` and no `static`. The place of a node is none: the engine, a parent or an animation may move it.
	/// - The statement is in `_process` or `_physics_process`, in no block but a `for` (eight at most) over what never
	///   changes, with nothing that leaves the function before it or that ends or skips those loops. The script neither calls that
	///   function nor names what stops it (`set_process`, `process_mode`), and its class is not known for no node.
	/// - The amount is the frame's delta, once, times or over factors that never change: numbers, constants, maths
	///   functions of those, members as `x` is that only the script's setup (`_init`, `_ready`) writes, and locals that hold
	///   such a value. The delta is that function's parameter or `get_process_delta_time()` and its like.
	/// - No other statement writes a variable of the name `x`, but the setup; no text of the script names it, and no
	///   property is written whose name the script works out as it runs. A container has no second holder.
	///
	/// So a step towards a target is none, in one statement (`x = lerp(x, target, delta)`) or in two
	/// (`var way := target - x`, `x += way * delta`): it depends on where `x` was.
	TIME_STEPPED,
	/// Arithmetic, as a percentage of the operations; NAN with no operation.
	ARITHMETIC_SHARE,
	/// Branches, as a percentage of the operations: each `if` (a conditional expression's too), `elif` and arm of a
	/// `match`; NAN with no operation.
	BRANCH_SHARE,
	/// Engine calls of `get_pixel`, `get_pixelv`, `set_pixel` or `set_pixelv` in a loop that counts up to a number, where
	/// the loop's variable says which pixel.
	PIXEL_LOOP,
	/// Writes of a `MultiMesh`'s instances: each engine call in a loop that sets one instance's transform, colour or custom
	/// data (on the `MultiMesh` or through the `RenderingServer`), where the loop's variable says which, and each write
	/// of the whole buffer, in a loop or not.
	INSTANCE_WRITES,
	/// Results of the hot path that the script's own logic is found to read: each variable that it writes and that the script
	/// reads elsewhere (a member on any line outside the hot path, those of a property's `set` or `get` and of a text
	/// that is its name included; a local on a later line of its function), each
	/// `return` of a value on the hot path's own lines, and each `emit()` or `emit_signal()` with a value for the
	/// signal. A read in `_draw`, or in a statement that
	/// writes a `MultiMesh`'s instances, is the drawing's and does not count. A write is a declaration, an assignment
	/// to the variable, to an element, to a part of a vector, colour or transform (`x`, `origin`, `a`) or to a property
	/// that the script declares, or a call on it that changes a container (`append`, `clear`, `sort`). A write to an
	/// engine object's property is none, and a loop variable is no result. 0 says that nothing was found in this script:
	/// a second name of the same list or object is not followed, and another script is not read.
	CPU_READS_RESULT,
	/// Calls of `new` on a class of the engine, an inner class or a constant that a `preload` gives, and engine calls of
	/// `instantiate` or `duplicate`, in a loop.
	ALLOCATIONS_IN_LOOP,
	/// Loops that place nodes one by one: those that assign a transform property, or call its setter, `rotate`,
	/// `translate`, `look_at` or their like, by an engine call, on a node that is the loop's variable, a variable of the
	/// script indexed by it (`props[index]`), or a local declared in the loop as either. The innermost loop counts, once.
	/// A function that a loop calls does not count: its caller may give it the same node each time.
	NODE_PER_ELEMENT,
	/// Unread calls (`StaticRead::unread_calls` names them): work that no other mark sees.
	UNREAD_CALLS,
	/// Results of the hot path that another script is found to be able to read: each member that it writes whose name
	/// does not start with `_`, each variable that this script does not declare, each property of an object that is not known to be the
	/// engine's, and each parameter whose elements it changes. A write is `CPU_READS_RESULT`'s, or a `set_pixel` or
	/// `set_pixelv` on the member. Of `node.owner.health`, `health` is what is written. 0 says that nothing was found in
	/// this script, with the limits of `CPU_READS_RESULT`.
	PUBLIC_RESULTS,
	/// `for` and `while` loops that the hot path runs, and calls of a container that may go over all its elements
	/// (`sort`, `fill`, `append_array`). With none, no recursive function and no unread call, it works on
	/// what its call is for, and on no more.
	LOOPS,
	/// Functions that the hot path calls and that may call themselves, directly or through others: each may run any number
	/// of times. One between two such functions counts too.
	RECURSIVE_FUNCTIONS,
	/// Writes of `INSTANCE_WRITES`, and loops of `NODE_PER_ELEMENT`, that give a place worked out from the time alone:
	/// each value written names a variable that `TIME_STEPPED` proves, wherever in the script it is stepped, and nothing
	/// else but the loop's variable and what never changes, as there. A loop counts where each of its writes to a node is
	/// such an assignment, or a call of a transform property's setter.
	TIME_PLACED,
	COUNT,
};

inline constexpr std::size_t MARK_COUNT = static_cast<std::size_t>(Mark::COUNT);

/// The mark's name as a metric: `static.untyped_in_loop`.
std::string_view mark_name(Mark mark);

/// The mark of that metric name, if there is one.
std::optional<Mark> mark_named(std::string_view name);

/// The value of every mark over one hot path.
struct Marks {
	std::array<double, MARK_COUNT> values{};

	double operator[](Mark mark) const { return values[static_cast<std::size_t>(mark)]; }
};

inline constexpr std::uint32_t NOT_FOUND = static_cast<std::uint32_t>(-1);

/// A function of the script or of one of its inner classes.
struct ScriptFunction {
	std::string name;
	/// The inner class it is in (`Outer.Inner`), empty for the script's own.
	std::string owner;
	/// From its `func` to its last statement.
	LineRange lines;
	/// Whether the engine calls it itself, a frame or an input event: `_process`, `_physics_process`, `_draw`,
	/// `_input`.
	bool per_frame_root = false;
	/// Whether it is a root, or a root calls it, directly or through other functions of the script.
	bool per_frame = false;
	/// Whether such a root is `_physics_process`, so that it runs in the physics step; and whether one is any other, so
	/// that it runs outside it. Both may be.
	bool in_physics_step = false;
	bool in_process_step = false;
};

/// A loop of a function.
struct ScriptLoop {
	LineRange lines;
	/// Its place in `StaticRead::functions`.
	std::uint32_t function = 0;
	/// The loops of its function that it is in, itself included.
	std::uint32_t depth = 1;
	/// What a `for` runs over, or a `while`'s condition, as the script writes it.
	std::string iterated;
};

/// A cost scope in the script: a `GubbinsScope.begin` or `begin_for` and its `end` or `end_with`.
///
/// Its end is the first one after it, in its function, that is no deeper than it and that no later scope takes. A
/// deeper end is an early exit, and is the scope's end only where nothing else is.
struct ScopeSite {
	/// Its name, where the script writes it as a literal or as a constant of its own; else empty.
	std::string name;
	/// The first argument as the script writes it.
	std::string name_text;
	/// The object of a `begin_for`, as the script writes it; empty for `begin`.
	std::string subject;
	/// From its begin to its end, or to its function's last line where it has none.
	LineRange lines;
	/// Its place in `StaticRead::functions`.
	std::uint32_t function = 0;
	/// Whether its begin is in a loop.
	bool in_loop = false;
	/// Whether an end was found.
	bool closed = false;
	/// Which end of the script it is: two scopes with one end are two ways to begin the same work. `NOT_FOUND` where it
	/// has none.
	std::uint32_t end = NOT_FOUND;
	/// Whether the script gives it its elements (`GubbinsScope.elements`) or a result (`end_with`).
	bool notes_elements = false;
	bool notes_result = false;
};

/// A call whose body was not read (see "an unread call", beside `Mark`).
struct UnreadCall {
	/// What is called, with the name it is called on where that is one word: `enemy.think`.
	std::string name;
	std::uint32_t line = 0;
};

/// The calls in one line of text, each with its line: "enemy.think (line 12), wind.at (line 14)". Those past the first
/// eight are left out, and "..." says so.
std::string unread_text(std::span<const UnreadCall> calls);

/// The `lines` of `source`, each ended by a line break, but at most `most` of them.
std::string source_lines(std::string_view source, LineRange lines, std::uint32_t most);

/// What a script says of its own cost without being run: its functions and which run every frame, its loops, its cost
/// scopes, and the marks over any of its lines. It keeps no view of the source.
class StaticRead {
public:
	/// Reads `source`. Never fails: a malformed script gives what could be read, and `is_complete` is false. The work
	/// is linear in the source's size.
	static StaticRead of(std::string_view source);

	/// Whether every string and bracket of the source closes.
	bool is_complete() const { return complete_; }
	/// In the script's order.
	std::span<const ScriptFunction> functions() const { return functions_; }
	std::span<const ScriptLoop> loops() const { return loops_; }
	std::span<const ScopeSite> scopes() const { return scopes_; }

	/// At how many places the script runs a scope of that name. Scopes that share an end are one place, begun in one of
	/// several ways.
	std::size_t places_of(std::string_view name) const;

	/// The place in `functions` of the one that holds `line`, or `NOT_FOUND`.
	std::uint32_t function_at(std::uint32_t line) const;

	/// The marks of the hot path that starts on `lines`: those lines and every function of the script that they call,
	/// directly or through others. A call is followed when it is `f()` or `self.f()`, and when it is `object.f()` on an
	/// object known to be of an inner class of the script that has an `f`.
	Marks marks(LineRange lines) const;
	/// The marks of `lines` alone.
	Marks marks_of_lines(LineRange lines) const;
	/// The marks of the cost scope at `scope` in `scopes`: those of its lines and of what they call, less the lines of
	/// every scope that runs inside it, there or in a function it calls, and less what only those lines call. So they
	/// are of the work that the scope's own time is of.
	Marks marks_of_scope(std::size_t scope) const;
	/// The unread calls of the hot path that starts on `lines`, or of the scope at `scope` (`marks_of_scope`), each
	/// name once, at its first line.
	std::vector<UnreadCall> unread_calls(LineRange lines) const;
	std::vector<UnreadCall> unread_calls_of_scope(std::size_t scope) const;

private:
	friend class StaticReader;

	/// One thing the marks count.
	enum class Event : std::uint8_t {
		UNTYPED_USE,
		CONTAINER,
		STRING,
		ENGINE_CALL,
		/// A call that may be the engine's: an unread call too.
		NAMED_CALL,
		/// An assignment to a transform property that may be a call into the engine.
		NAMED_WRITE,
		/// Any other read or write of a property that is the engine's, or may be: no operation.
		ACCESS,
		LOOP,
		OTHER_CALL,
		UNREAD_CALL,
		ARITHMETIC,
		BRANCH,
		NODE_LOOKUP,
		/// An operator that may join texts or lists: an operation, but no arithmetic.
		OPERATOR,
		NESTED_SAME,
		TIME_STEP,
		TIME_PLACE,
		PIXEL,
		INSTANCE,
		INSTANCE_BUFFER,
		ALLOCATION,
		NODE_WRITE,
		EMIT,
		RETURN_VALUE,
		NONE,
	};
	static constexpr std::size_t EVENT_COUNT = static_cast<std::size_t>(Event::NONE) + 1;

	struct EventAt {
		std::uint32_t line = 0;
		Event event = Event::NONE;
		bool in_loop = false;
	};

	/// A call of one function of the script by another.
	struct Call {
		std::uint32_t line = 0;
		std::uint32_t callee = 0;
		bool in_loop = false;
	};

	/// What a statement does to a variable.
	enum class Access : std::uint8_t {
		READ,
		WRITE,
		PAINT, ///< Sets a pixel of the picture it holds.
	};

	/// A read or a write of a variable of the script.
	struct Use {
		/// The variable: its owner or function, and its name.
		std::uint64_t variable = 0;
		std::uint32_t line = 0;
		std::uint32_t function = 0;
		Access access = Access::READ;
		bool local = false;
		/// Whether other scripts may read it: a member whose name does not start with `_`.
		bool shared = false;
	};

	/// How a hot path runs a function: not at all, once for each run of its own, or in a loop.
	enum class Reached : std::uint8_t { NO, ONCE, IN_LOOP };

	/// A hot path: its lines, those that are not its own work, and the functions it reaches.
	struct Path {
		LineRange lines;
		/// Apart from each other, in order.
		std::vector<LineRange> left_out;
		/// One entry a function.
		std::vector<Reached> reached;

		bool leaves_out(std::uint32_t line) const;
		/// Whether what is on `line` of the function at `function` is its work.
		bool holds(std::uint32_t line, std::uint32_t function) const;
	};

	/// Events counted, out of a loop and in one.
	using Tally = std::array<std::array<std::uint32_t, 2>, EVENT_COUNT>;

	/// The path of `lines` that reaches nothing.
	Path path_alone(LineRange lines) const;
	/// The path of `lines`, and that of the scope at `scope`, each with the functions it reaches.
	Path path_from(LineRange lines) const;
	Path path_of_scope(std::size_t scope) const;
	/// Follows the calls on `lines` into what `path` reaches.
	void follow(LineRange lines, Path &path) const;
	Marks marks_of(const Path &path) const;
	std::vector<UnreadCall> unread_on(const Path &path) const;
	/// The variables written on `path` and read elsewhere.
	std::size_t results_read(const Path &path) const;
	/// The variables written there that other scripts may read.
	std::size_t results_shared(const Path &path) const;

	std::vector<ScriptFunction> functions_;
	std::vector<ScriptLoop> loops_;
	std::vector<ScopeSite> scopes_;
	/// By function: whether it may call itself, or runs between two that may.
	std::vector<bool> recursive_;
	/// Each in the order of its lines, but for the uses.
	std::vector<EventAt> events_;
	std::vector<Call> calls_;
	std::vector<Use> uses_;
	std::vector<UnreadCall> unread_;
	bool complete_ = true;
};

} // namespace gubbins::advisor
