#include "modules/advisor/logic/static_read.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "modules/advisor/logic/engine_api.h"
#include "modules/advisor/logic/gdscript_names.h"
#include "modules/advisor/logic/gdscript_reader.h"
#include "modules/advisor/logic/mark_proof.h"
#include "modules/advisor/logic/script_facts.h"

namespace gubbins::advisor {

namespace {

/// Each mark's name, in the enum's order.
constexpr std::array<std::string_view, MARK_COUNT> MARK_NAMES{ "static.untyped_in_loop", "static.variant_containers",
	"static.string_building", "static.engine_calls_in_loop", "static.possible_engine_calls_in_loop",
	"static.engine_call_share", "static.node_lookups", "static.nested_same", "static.time_stepped",
	"static.arithmetic_share", "static.branch_share", "static.pixel_loop", "static.instance_writes",
	"static.cpu_reads_result", "static.allocations_in_loop", "static.node_per_element", "static.unread_calls",
	"static.public_results", "static.loops", "static.recursive_functions", "static.time_placed" };
static_assert(!MARK_NAMES.back().empty());

/// The root the engine calls in the physics step.
constexpr std::string_view PHYSICS_ROOT = "_physics_process";
constexpr std::array<std::string_view, 4> PER_FRAME_ROOTS{ "_process", PHYSICS_ROOT, "_draw", "_input" };

constexpr std::array<std::string_view, 7> LOOKUPS{ "get_node", "get_node_or_null", "find_child", "find_children",
	"find_parent", "get_nodes_in_group", "get_first_node_in_group" };

constexpr std::array<std::string_view, 4> PIXEL_CALLS{ "get_pixel", "get_pixelv", "set_pixel", "set_pixelv" };

/// Those that change the picture.
constexpr std::array<std::string_view, 2> PAINTING_CALLS{ "set_pixel", "set_pixelv" };

/// The global functions that keep a value which grows with the time within a range.
constexpr std::array<std::string_view, 4> WRAPS{ "fmod", "fposmod", "wrap", "wrapf" };

constexpr std::array<std::string_view, 8> INSTANCE_SETTERS{ "set_instance_transform", "set_instance_transform_2d",
	"set_instance_color", "set_instance_custom_data", "multimesh_instance_set_transform",
	"multimesh_instance_set_transform_2d", "multimesh_instance_set_color", "multimesh_instance_set_custom_data" };

constexpr std::array<std::string_view, 4> INSTANCE_BUFFERS{ "set_buffer", "set_buffer_interpolated",
	"multimesh_set_buffer", "multimesh_set_buffer_interpolated" };

constexpr std::array<std::string_view, 8> TEXT_METHODS{ "format", "join", "num", "num_int64", "pad_decimals",
	"pad_zeros", "path_join", "repeat" };

constexpr std::array<std::string_view, 7> GROWING_METHODS{ "append", "append_array", "push_back", "push_front",
	"insert", "merge", "resize" };

/// The value types with small letters, whose constructors look like functions.
constexpr std::array<std::string_view, 3> NUMBER_TYPES{ "bool", "float", "int" };

/// The value types that are no numbers, vectors or the like: `+` joins the first ones, and the others have none.
constexpr std::array<std::string_view, 8> NO_NUMBERS{ "Array", "Callable", "Dictionary", "NodePath", "RID", "Signal",
	"String", "StringName" };

/// The general functions that give a number.
constexpr std::array<std::string_view, 7> NUMBER_GIVING{ "len", "randf", "randf_range", "randfn", "randi", "randi_range",
	"typeof" };

/// The calls that change a container without growing it.
constexpr std::array<std::string_view, 12> CHANGING_METHODS{ "assign", "clear", "erase", "fill", "pop_at", "pop_back",
	"pop_front", "remove_at", "reverse", "shuffle", "sort", "sort_custom" };

/// The properties that place or show a node, which a script seldom gives to anything else.
constexpr std::array<std::string_view, 14> TRANSFORM_PROPERTIES{ "position", "global_position", "rotation",
	"rotation_degrees", "global_rotation", "global_rotation_degrees", "scale", "global_scale", "transform",
	"global_transform", "quaternion", "visible", "modulate", "self_modulate" };

/// The parts of a vector, a colour, a quaternion or a transform: a write to one is a write to its variable.
constexpr std::array<std::string_view, 10> VALUE_PARTS{ "x", "y", "z", "w", "r", "g", "b", "a", "origin", "basis" };

/// The calls of an object, a callable or a signal that run code which their name does not say.
constexpr std::array<std::string_view, 18> DISPATCHES{ "call", "callv", "call_deferred", "call_deferred_thread_group",
	"call_group", "call_group_flags", "call_thread_safe", "emit", "emit_signal", "notification",
	"notify_deferred_thread_group", "notify_group", "notify_group_flags", "notify_thread_safe", "propagate_call",
	"propagate_notification", "rpc", "rpc_id" };

/// The calls of a container that work on one element of it, or on none; any other may go over them all.
constexpr std::array<std::string_view, 12> SINGLE_METHODS{ "append", "back", "front", "get", "get_or_add", "is_empty",
	"is_read_only", "pick_random", "pop_back", "push_back", "set", "size" };

/// The calls of a container that run a callable for its elements.
constexpr std::array<std::string_view, 9> ELEMENT_DISPATCHES{ "all", "any", "bsearch_custom", "filter", "find_custom",
	"map", "reduce", "rfind_custom", "sort_custom" };

/// The words that stand for no variable, though the reader takes them for names.
constexpr std::array<std::string_view, 5> NO_VARIABLES{ "self", "super", "true", "false", "null" };

/// The names of the numbers that the language has.
constexpr std::array<std::string_view, 4> NUMBER_NAMES{ "INF", "NAN", "PI", "TAU" };

/// The calls that turn or move a node by an amount.
constexpr std::array<std::string_view, 9> STEPPING_METHODS{ "rotate", "rotate_x", "rotate_y", "rotate_z",
	"rotate_object_local", "global_rotate", "translate", "translate_object_local", "global_translate" };

/// The calls that place a node, beside `set_` and a transform property.
constexpr std::array<std::string_view, 2> PLACING_METHODS{ "look_at", "look_at_from_position" };

constexpr std::array<std::string_view, 12> ASSIGNMENTS{ "=", "+=", "-=", "*=", "/=", "%=", "**=", "&=", "|=", "^=",
	"<<=", ">>=" };

constexpr std::array<std::string_view, 11> ARITHMETIC_OPERATORS{ "+", "-", "*", "/", "%", "**", "&", "|", "^", "<<",
	">>" };

/// The functions that the engine calls once a frame, with the frame's delta, and what stops it.
constexpr std::array<std::string_view, 2> FRAME_FUNCTIONS{ "_process", PHYSICS_ROOT };
constexpr std::array<std::string_view, 5> FRAME_STOPS{ "process_mode", "set_physics_process", "set_process",
	"set_process_mode", "set_script" };
/// The calls that give that delta.
constexpr std::array<std::string_view, 2> DELTA_CALLS{ "get_physics_process_delta_time", "get_process_delta_time" };

/// The operators that take no text and no list, on either side.
constexpr std::array<std::string_view, 4> NUMBER_OPERATORS{ "*", "/", "-", "**" };

constexpr std::string_view SCOPE_CLASS = "GubbinsScope";
constexpr std::string_view SETTER = "set_";
constexpr std::string_view SERVER_PREFIX = "multimesh_";

/// The function being read where it is none, which no local is of.
constexpr std::uint32_t NO_FUNCTION = NOT_FOUND - 1;

/// The operators whose result is a built-in value, whatever they are between. `+` is not one: of two arrays it gives an
/// array.
constexpr std::array<std::string_view, 20> VALUE_OPERATORS{ "-", "*", "/", "%", "**", "&", "|", "^", "<<", ">>", "~",
	"==", "!=", "<", ">", "<=", ">=", "&&", "||", "!" };

/// The words that give a truth value.
constexpr std::array<std::string_view, 5> VALUE_KEYWORDS{ "and", "or", "not", "in", "is" };

/// The calls of a container that give an element of it, one like it, or a number or a truth value.
constexpr std::array<std::string_view, 5> ELEMENT_METHODS{ "back", "front", "pick_random", "pop_back", "pop_front" };
constexpr std::array<std::string_view, 4> SAME_CONTAINER{ "duplicate", "duplicate_deep", "filter", "slice" };
constexpr std::array<std::string_view, 9> CONTAINER_FACTS{ "bsearch", "count", "find", "has", "has_all", "hash",
	"is_empty", "rfind", "size" };

/// The methods of a value that may give an object, and those that give a container with no type.
constexpr std::array<std::string_view, 7> OBJECT_GIVING{ "call", "callv", "decode_var", "get_object", "intersect_3",
	"intersects_ray", "intersects_segment" };
constexpr std::array<std::string_view, 2> LIST_GIVING{ "get_bound_arguments", "get_connections" };

/// The global functions whose result may be more than a value.
constexpr std::array<std::string_view, 11> ANY_GIVING{ "bytes_to_var", "bytes_to_var_with_objects", "convert",
	"dict_to_inst", "get_stack", "inst_to_dict", "instance_from_id", "preload", "str_to_var", "type_convert",
	"weakref" };

/// How long a chain of members, calls and indices is followed for its type, and how deep in brackets, so that a script
/// of any shape is read in time linear in its size.
constexpr std::size_t MOST_LINKS = 16;
constexpr std::size_t MOST_NESTED = 4;

/// How many tokens are looked at to tell whether a value never changes, or which element it is; past them that is not
/// known.
constexpr std::uint32_t MOST_STEP_TOKENS = 256;

/// How many unread calls `unread_text` names.
constexpr std::size_t MOST_NAMED = 8;

/// How many of the loops around a loop or a step are looked at, so deep nesting costs no more.
constexpr std::size_t OUTER_LOOPS = 8;

template <std::size_t Count>
bool is_one_of(const std::array<std::string_view, Count> &names, std::string_view name) {
	return std::find(names.begin(), names.end(), name) != names.end();
}

/// Whether `name` is written as a class or a constant is.
bool starts_with_capital(std::string_view name) {
	return !name.empty() && name.front() >= 'A' && name.front() <= 'Z';
}

/// Marks a variable's key as a function's local, so it never meets a member's.
constexpr std::uint64_t LOCAL_KEY = std::uint64_t{ 1 } << 63U;
/// Marks the key of a name that this class does not declare: the script's that it extends, or another object's.
constexpr std::uint64_t OUTSIDE_KEY = std::uint64_t{ 1 } << 62U;

enum class TypeKind : std::uint8_t {
	UNKNOWN,
	VALUE, ///< A built-in value.
	ENGINE, ///< An object of a class of the engine, or that class itself.
	SCRIPT, ///< An object of a class of a script, or that class itself.
};

/// What the script says of an object's class, or of its elements' for a container.
struct Type {
	TypeKind kind = TypeKind::UNKNOWN;
	/// The class, for `ENGINE`.
	EngineClass engine = 0;
	/// Whether it is a container of them: a value itself.
	bool elements = false;
	/// Whether that container is a dictionary, whose loops run over its keys.
	bool keyed = false;
	/// The owner number of the class, for `SCRIPT`, where it is an inner class of the script being read; else 0.
	std::uint32_t owner = 0;
	/// Whether the value, or each element, is known for a number, a vector or the like: a single value that no one else
	/// holds, and whose `+` is arithmetic.
	bool number = false;

	bool is_value() const { return elements || kind == TypeKind::VALUE; }
	bool is_number() const { return number && !elements; }
	bool is_object_of(TypeKind of) const { return !elements && kind == of; }
};

/// A built-in value that holds no elements, and one known for a number; an array of values, and one of numbers; and a
/// container of elements of any type.
constexpr Type A_VALUE{ TypeKind::VALUE, 0, false, false, 0, false };
constexpr Type A_NUMBER{ TypeKind::VALUE, 0, false, false, 0, true };
constexpr Type VALUE_ARRAY{ TypeKind::VALUE, 0, true, false, 0, false };
constexpr Type NUMBER_ARRAY{ TypeKind::VALUE, 0, true, false, 0, true };
constexpr Type ANY_CONTAINER{ TypeKind::UNKNOWN, 0, true, false, 0, false };

/// What a declaration says of a variable.
struct Variable {
	/// Its class, declared or inferred.
	Type type;
	bool untyped = false;
	/// An `Array` or a `Dictionary` with no element type.
	bool container = false;
	/// A packed array, or a container with an element type.
	bool typed_container = false;
	bool string = false;
	bool constant = false;
	/// Its value is written as a number.
	bool number = false;
	/// Whether it is a member whose reads or writes run code of their own, and whether it is `static`.
	bool accessor = false;
	bool shared_by_all = false;
	/// Whether it is a constant that a `preload` gives.
	bool preloaded = false;
	/// Its value where that is one string.
	std::string_view text;
};

struct Declaration {
	Variable variable;
	/// The first token of its value, or `NOT_FOUND`.
	std::uint32_t value = NOT_FOUND;
};

enum class LocalKind : std::uint8_t { LOCAL, PARAMETER, LOOP };

/// What the function being read knows of one name.
struct Local {
	Variable variable;
	/// The function that declares it: any other makes the rest stale.
	std::uint32_t function = NOT_FOUND;
	LocalKind kind = LocalKind::LOCAL;
	bool in_loop = false;
	/// Whether it is the frame's delta.
	bool delta = false;
	/// Whether it is the variable of a loop that counts up to a number.
	bool counts = false;
	/// The statement that declares it.
	std::uint32_t statement = 0;
	/// The tokens it takes its value from, or those of what its loop runs over: `NOT_FOUND` for none.
	std::uint32_t value = NOT_FOUND;
	std::uint32_t value_end = NOT_FOUND;
};

/// The type of an element of `container`: by an index, or as a loop gives it where `looped`.
Type element_of(const Type &container, bool looped) {
	if (!container.elements) {
		// An index or a loop over any other value (a string, a vector, a number) gives a value.
		return container.number ? A_NUMBER : (container.kind == TypeKind::VALUE ? A_VALUE : Type{});
	}
	if (looped && container.keyed) {
		return Type{};
	}
	return Type{ container.kind, container.engine, false, false, container.owner, container.number };
}

/// The type that the word `name` stands for.
Type type_named(std::string_view name) {
	if (const std::optional<EngineClass> known = engine_class(name)) {
		return Type{ TypeKind::ENGINE, *known, false, false, 0, false };
	}
	if (name == "Variant") {
		return Type{};
	}
	if (name == "Array" || name == "Dictionary") {
		return Type{ TypeKind::UNKNOWN, 0, true, name == "Dictionary", 0, false };
	}
	if (is_value_type(name)) {
		if (name.starts_with("Packed")) {
			return name == "PackedStringArray" ? VALUE_ARRAY : NUMBER_ARRAY;
		}
		return is_one_of(NO_NUMBERS, name) ? A_VALUE : A_NUMBER;
	}
	if (is_one_of(NUMBER_TYPES, name) || is_one_of(NUMBER_NAMES, name)) {
		return A_NUMBER;
	}
	return name == "void" ? A_VALUE : Type{ TypeKind::SCRIPT, 0, false, false, 0, false };
}

/// The type of a variable: its declared or inferred one, or the one that its value shows.
Type variable_type(const Variable &variable) {
	if (variable.type.kind != TypeKind::UNKNOWN || variable.type.elements) {
		return variable.type;
	}
	if (variable.typed_container) {
		return VALUE_ARRAY;
	}
	if (variable.container) {
		return ANY_CONTAINER;
	}
	if (variable.number) {
		return A_NUMBER;
	}
	return variable.string ? A_VALUE : Type{};
}

/// A statement's assignment: the places of its tokens, `NOT_FOUND` where it has none.
struct Assignment {
	std::uint32_t op = NOT_FOUND;
	/// The variable at the start of what it writes to.
	std::uint32_t base = NOT_FOUND;
	/// The node's transform property that it writes.
	std::uint32_t property = NOT_FOUND;
	/// Whether it writes a property of another object that the script does not declare: no change to the variable.
	bool foreign = false;
	/// The property of another object that it writes, or writes a part or an element of: `health` of
	/// `node.owner.health`.
	std::uint32_t member = NOT_FOUND;
};

/// A variable that a token names.
struct Found {
	/// Null for a name that the script does not declare.
	const Variable *variable = nullptr;
	/// Set for a local.
	const Local *local = nullptr;
	std::uint64_t key = 0;
	/// For a member, the number of the class that declares it.
	std::uint32_t owner = 0;
};

/// What a call runs.
struct Callee {
	/// A function of the script, or `NOT_FOUND`.
	std::uint32_t function = NOT_FOUND;
	/// Whether it is the engine's: the class it is made on is known, and has it from the engine.
	bool engine = false;
	/// Whether every class that could have it was seen, down to the engine's.
	bool known = false;
};

/// What is found of whether a value never changes, or only with the time.
struct Rests {
	std::uint32_t tokens_left = MOST_STEP_TOKENS;
	/// Whether it may name variables that a step may make a function of the time: `timed` takes their name numbers.
	bool allows_time = false;
	std::vector<std::uint32_t> timed;
	/// The locals already followed, by name number.
	std::vector<std::uint32_t> followed;
	/// The statement that is read: a local declared from there on is another variable of its name.
	std::uint32_t before = NOT_FOUND;
};

/// Tokens from `first` up to `end`.
struct Range {
	std::uint32_t first = 0;
	std::uint32_t end = 0;
};

/// `part` as a percentage of `whole`, or NAN of nothing.
double share(std::uint32_t part, std::uint32_t whole) {
	return whole == 0 ? std::numeric_limits<double>::quiet_NaN()
					  : 100.0 * static_cast<double>(part) / static_cast<double>(whole);
}

} // namespace

std::string_view mark_name(Mark mark) {
	const std::size_t index = static_cast<std::size_t>(mark);
	return index < MARK_COUNT ? MARK_NAMES[index] : std::string_view();
}

std::string unread_text(std::span<const UnreadCall> calls) {
	std::string text;
	for (std::size_t index = 0; index < calls.size() && index < MOST_NAMED; ++index) {
		text += (index > 0 ? ", " : "") + calls[index].name + " (line " + std::to_string(calls[index].line) + ")";
	}
	return calls.size() > MOST_NAMED ? text + ", ..." : text;
}

std::string source_lines(std::string_view source, LineRange lines, std::uint32_t most) {
	std::string taken;
	std::uint32_t line = 1;
	std::uint32_t count = 0;
	for (std::size_t at = 0; at < source.size() && line <= lines.last && count < most; ++line) {
		const std::size_t end = std::min(source.find('\n', at), source.size());
		if (lines.contains(line)) {
			taken += source.substr(at, end - at);
			taken += '\n';
			++count;
		}
		at = end + 1;
	}
	return taken;
}

std::optional<Mark> mark_named(std::string_view name) {
	for (std::size_t index = 0; index < MARK_COUNT; ++index) {
		if (MARK_NAMES[index] == name) {
			return static_cast<Mark>(index);
		}
	}
	return std::nullopt;
}

/// Fills a `StaticRead` from a script's statements, in two passes: what the script declares, then each function.
class StaticReader {
public:
	StaticReader(const ScriptText &text, StaticRead &out) :
			text_(text), tokens_(text.tokens), statements_(text.statements), out_(out) {}

	void read() {
		intern_names();
		match_brackets();
		number_classes();
		read_declarations();
		facts_.read(text_, ids_, names_.size(), matches_, inside_, bodies_);
		settle_members();
		infer_members();
		const std::uint32_t count = static_cast<std::uint32_t>(bodies_.size());
		for (std::uint32_t index = 0; index < count; ++index) {
			read_function(index);
		}
		read_uses_elsewhere();
		settle_nested_loops();
		settle_time_places();
		find_recursion();
		find_per_frame();
	}

private:
	using Event = StaticRead::Event;
	using Access = StaticRead::Access;

	struct OpenLoop {
		/// Its statement, and the one past its block.
		std::uint32_t statement = 0;
		std::uint32_t end = 0;
		/// Whether it is a `for`, and the tokens of what that runs over.
		bool is_for = false;
		Range over;
		/// The variable that it runs over, by itself, where that is known for a container (`Found::key`), and its name
		/// number: `NOT_FOUND` for none.
		std::uint64_t list = 0;
		std::uint32_t list_name = NOT_FOUND;
		/// Whether it writes to nodes, and whether each such write gives a place that rests on the time by the
		/// variables `timed`; `placed` is the event that waits for that to be proven.
		bool writes_node = false;
		bool places_by_time = true;
		std::vector<std::uint32_t> timed;
		std::uint32_t placed = 0;
		Conditions proven = 0U;
	};

	struct OpenScope {
		std::uint32_t site = 0;
		std::uint32_t indent = 0;
		/// The last deeper end after it: its line, 0 for none, and which end it is.
		std::uint32_t early_end = 0;
		std::uint32_t early = NOT_FOUND;
	};

	/// A name that a declaration hides until the statement `statement` or the token `token`, and what it stood for.
	struct Hidden {
		std::uint32_t id = 0;
		std::uint32_t statement = 0;
		std::uint32_t token = NOT_FOUND;
		Local before;
	};

	/// A member whose type is its value's: its key, its class, its name's token and the end of its statement's.
	struct InferredMember {
		std::uint64_t key = 0;
		std::uint32_t owner = 0;
		std::uint32_t name = 0;
		std::uint32_t end = 0;
	};

	/// A loop over the list of a loop around it, `lines`, where a call may give the variable another list.
	struct PendingLoop {
		std::uint32_t event = 0;
		LineRange lines;
	};

	/// A write of a place that rests on the time where every variable of `timed` is a function of it, and what is proven
	/// of the write.
	struct PendingPlace {
		std::uint32_t event = 0;
		Conditions proven = 0U;
		std::vector<std::uint32_t> timed;
	};

	// The tokens.

	const Token &token(std::uint32_t at) const { return tokens_[at]; }

	bool is_at(std::uint32_t at, std::uint32_t end, std::string_view text) const {
		return at < end && tokens_[at].is(text);
	}

	bool is_keyword(std::uint32_t at, std::uint32_t end, std::string_view text) const {
		return is_at(at, end, text) && tokens_[at].kind == TokenKind::KEYWORD;
	}

	bool is_name(std::uint32_t at, std::uint32_t end) const {
		return at < end && tokens_[at].kind == TokenKind::NAME;
	}

	std::uint32_t head_of(const Statement &statement) const { return statement_head(tokens_, statement); }

	/// Whether the token `back` places before `at`, in a statement from `first`, is `text`.
	bool is_before(std::uint32_t at, std::uint32_t back, std::uint32_t first, std::string_view text) const {
		return at >= first + back && is_at(at - back, at, text);
	}

	/// The place just past the bracket that closes the one at `open`, or `end`.
	std::uint32_t past_brackets(std::uint32_t open, std::uint32_t end) const {
		return matches_[open] == NOT_FOUND ? end : std::min(matches_[open] + 1, end);
	}

	/// The source from the token `first` up to the token `end`, as written.
	std::string source_of(std::uint32_t first, std::uint32_t end) const {
		if (first >= end) {
			return std::string();
		}
		const std::string_view last = token(end - 1).text;
		const char *start = token(first).text.data();
		return std::string(start, static_cast<std::size_t>(last.data() + last.size() - start));
	}

	/// Whether the token at `at` is a word that stands for a variable, not a call or a member of something else.
	bool is_mention(std::uint32_t at, std::uint32_t first, std::uint32_t end) const {
		if (!is_name(at, end) || is_at(at + 1, end, "(")) {
			return false;
		}
		return !is_before(at, 1, first, ".") || is_own(at, first);
	}

	/// Whether the token at `at` is what a plain `self.` reaches.
	bool is_own(std::uint32_t at, std::uint32_t first) const {
		return is_before(at, 1, first, ".") && is_before(at, 2, first, "self") && !is_before(at, 3, first, ".");
	}

	/// Finds the bracket that each one opens or closes, or `NOT_FOUND`, and the one that each token is in.
	void match_brackets() {
		matches_.assign(tokens_.size(), NOT_FOUND);
		inside_.assign(tokens_.size(), NOT_FOUND);
		std::vector<std::uint32_t> open;
		const std::uint32_t count = static_cast<std::uint32_t>(tokens_.size());
		for (std::uint32_t at = 0; at < count; ++at) {
			inside_[at] = open.empty() ? NOT_FOUND : open.back();
			if (opens_bracket(token(at))) {
				open.push_back(at);
			} else if (closes_bracket(token(at)) && !open.empty()) {
				matches_[at] = open.back();
				matches_[open.back()] = at;
				open.pop_back();
			}
		}
	}

	// The types.

	/// The type that the word `name` stands for, an inner class of the script known for what it is.
	Type class_named(std::string_view name) const {
		Type type = type_named(name);
		if (type.kind == TypeKind::SCRIPT) {
			if (enums_.contains(name)) {
				return A_NUMBER;
			}
			const auto inner = classes_.find(name);
			type.owner = inner != classes_.end() ? inner->second : 0U;
		}
		return type;
	}

	/// The type of the class written at `at`: `Node`, `Outer.Inner`, or an enumeration of an engine's class.
	Type class_written(std::uint32_t at, std::uint32_t end) const {
		Type type = is_name(at, end) ? class_named(token(at).text) : Type{};
		if (is_at(at + 1, end, ".")) {
			if (type.kind == TypeKind::ENGINE) {
				return A_VALUE;
			}
			// Something inside that class, and not the class itself.
			type.owner = 0;
		}
		return type;
	}

	/// The type written from the token `at`, in tokens that end at `end`: a class's, `Array[Node]` or
	/// `Dictionary[int, Node]`.
	Type type_written(std::uint32_t at, std::uint32_t end) const {
		const bool keyed = is_at(at, end, "Dictionary");
		if ((!keyed && !is_at(at, end, "Array")) || !is_at(at + 1, end, "[")) {
			return class_written(at, end);
		}
		std::uint32_t inner = at + 2;
		if (keyed) {
			while (inner < end && !token(inner).is(",")) {
				++inner;
			}
			++inner;
		}
		// Of values, or of what is not known, it is a container all the same; one of containers has no single values.
		Type type = class_written(inner, end);
		type.number = type.number && !type.elements;
		type.elements = true;
		type.keyed = keyed;
		return type;
	}

	/// The type of what the method or the property at `name` gives on an object of the type `on`.
	Type member_type(const Type &on, std::uint32_t name, bool called) const {
		const std::string_view text = token(name).text;
		if (on.elements) {
			return called ? container_result(on, text) : Type{};
		}
		if (on.kind == TypeKind::VALUE) {
			if (called && is_one_of(LIST_GIVING, text)) {
				return ANY_CONTAINER;
			}
			if (on.number && !(called && text == "to_html")) {
				// A part of a vector, or what a method makes of one.
				return !called || is_value_method(text) ? A_NUMBER : Type{};
			}
			return !called || (is_value_method(text) && !is_one_of(OBJECT_GIVING, text)) ? A_VALUE : Type{};
		}
		if (called && text == "new") {
			return on;
		}
		if (on.kind == TypeKind::SCRIPT && on.owner != 0) {
			return inner_member_type(on.owner, name, called);
		}
		if (on.kind != TypeKind::ENGINE) {
			return Type{};
		}
		const std::optional<EngineResult> result = engine_result(on.engine, text);
		if (!result.has_value()) {
			return Type{};
		}
		if (result->gives == EngineGives::OBJECT) {
			return Type{ TypeKind::ENGINE, result->type, result->elements, false, 0, false };
		}
		if (result->gives == EngineGives::ANYTHING) {
			return ANY_CONTAINER;
		}
		if (result->elements) {
			return VALUE_ARRAY;
		}
		return !called && is_one_of(TRANSFORM_PROPERTIES, text) ? A_NUMBER : A_VALUE;
	}

	/// The type of what the method `name` of the container `on` gives.
	static Type container_result(const Type &on, std::string_view name) {
		if (is_one_of(ELEMENT_METHODS, name)) {
			return element_of(on, false);
		}
		if (is_one_of(SAME_CONTAINER, name)) {
			return on;
		}
		if (name == "values") {
			return Type{ on.kind, on.engine, true, false, on.owner, on.number };
		}
		if (name == "keys" || name == "map") {
			return ANY_CONTAINER;
		}
		if (is_one_of(CONTAINER_FACTS, name)) {
			return A_NUMBER;
		}
		// A packed array gives values alone.
		return on.kind == TypeKind::VALUE && is_value_method(name) ? A_VALUE : Type{};
	}

	/// The type of what the method or the property at `name` gives on an object of the script's class at `owner`.
	Type inner_member_type(std::uint32_t owner, std::uint32_t name, bool called) const {
		if (!called) {
			if (const auto [member, of] = member_in(owner, ids_[name]); member != nullptr) {
				return variable_type(*member);
			}
		}
		for (std::size_t link = 0; link < MOST_LINKS; ++link) {
			if (called) {
				const auto function = by_owner_.find(pair_key(owner, ids_[name]));
				if (function != by_owner_.end()) {
					return returns_[function->second];
				}
			}
			const Type &base = bases_[owner];
			if (base.is_object_of(TypeKind::ENGINE)) {
				return member_type(base, name, called);
			}
			if (!base.is_object_of(TypeKind::SCRIPT) || base.owner == 0) {
				break;
			}
			owner = base.owner;
		}
		return Type{};
	}

	/// The variable numbered `id` of the script's class at `owner`: its own, or the first of the inner classes that it
	/// extends; null where none of them declares it. With it, the class that does.
	std::pair<const Variable *, std::uint32_t> member_in(std::uint32_t owner, std::uint32_t id) const {
		for (std::size_t link = 0; link < MOST_LINKS; ++link) {
			const auto member = members_.find(pair_key(owner, id));
			if (member != members_.end()) {
				return { &member->second, owner };
			}
			const Type &base = bases_[owner];
			if (!base.is_object_of(TypeKind::SCRIPT) || base.owner == 0) {
				break;
			}
			owner = base.owner;
		}
		return { nullptr, 0 };
	}

	/// The type of the word at `at`, which starts a chain or follows its `self.`; `called` where it is a call.
	Type word_type(std::uint32_t at, std::uint32_t first, bool called) const {
		const std::string_view text = token(at).text;
		if (called) {
			const Callee callee = own_callee(at, first);
			if (callee.function != NOT_FOUND) {
				return returns_[callee.function];
			}
			if (!is_before(at, 1, first, ".")) {
				if (is_value_type(text) || is_one_of(NUMBER_TYPES, text)) {
					return type_named(text);
				}
				if (text == "range") {
					return NUMBER_ARRAY;
				}
				if (is_maths_function(text) || is_one_of(NUMBER_GIVING, text)) {
					return A_NUMBER;
				}
				if (is_general_function(text) && !is_one_of(ANY_GIVING, text)) {
					return A_VALUE;
				}
			}
			return member_type(bases_[owner_], at, true);
		}
		const Found found = find(at, first);
		if (found.variable != nullptr) {
			return variable_type(*found.variable);
		}
		if (text == "true" || text == "false" || enums_.contains(text)) {
			return A_NUMBER;
		}
		const Type inherited = member_type(bases_[owner_], at, false);
		if (inherited.kind != TypeKind::UNKNOWN || inherited.elements || is_own(at, first)) {
			return inherited;
		}
		// A class, or an autoload: another script's object.
		return starts_with_capital(text) ? class_named(text) : Type{};
	}

	/// Where the chain of members, calls and indices that ends with the token `last` starts, no earlier than `first`,
	/// or `NOT_FOUND`.
	std::uint32_t chain_start(std::uint32_t last, std::uint32_t first) const {
		std::uint32_t at = last;
		for (std::size_t link = 0; link < MOST_LINKS; ++link) {
			if (closes_bracket(token(at))) {
				at = matches_[at];
				if (at == NOT_FOUND || at < first) {
					return NOT_FOUND;
				}
				if (at == first || !ends_operand(token(at - 1))) {
					return at;
				}
				--at;
			} else if (at >= first + 2 && token(at - 1).is(".")) {
				at -= 2;
			} else {
				return at;
			}
		}
		return NOT_FOUND;
	}

	/// The type of the tokens from `first` up to `end` where they are one chain; `nested` is how many brackets it is
	/// in.
	Type chain_type(std::uint32_t first, std::uint32_t end, std::size_t nested) const {
		Type type;
		std::uint32_t at = first;
		const Token &start = token(at);
		if (start.kind == TokenKind::NODE_PATH) {
			type = type_named("Node");
			++at;
		} else if (start.kind == TokenKind::STRING || start.kind == TokenKind::NUMBER) {
			type = start.kind == TokenKind::NUMBER ? A_NUMBER : A_VALUE;
			++at;
		} else if (opens_bracket(start)) {
			if (matches_[at] == NOT_FOUND) {
				return Type{};
			}
			if (start.is("(")) {
				type = type_of(at + 1, matches_[at], nested + 1);
			} else {
				type = type_named(start.is("[") ? "Array" : "Dictionary");
			}
			at = past_brackets(at, end);
		} else if (is_name(at, end)) {
			if (start.is("self") && is_at(at + 1, end, ".") && is_name(at + 2, end)) {
				at += 2;
			}
			const bool called = is_at(at + 1, end, "(");
			type = word_type(at, first, called);
			at = called ? past_brackets(at + 1, end) : at + 1;
		} else {
			return Type{};
		}
		while (at < end) {
			if (token(at).is(".") && is_name(at + 1, end)) {
				const bool called = is_at(at + 2, end, "(");
				type = member_type(type, at + 1, called);
				at = called ? past_brackets(at + 2, end) : at + 2;
			} else if (token(at).is("[")) {
				type = element_of(type, false);
				at = past_brackets(at, end);
			} else {
				return Type{};
			}
		}
		return type;
	}

	/// The type of the value of the tokens from `first` up to `end`: a chain's, the one that its last `as` names, or that
	/// of what its operators give.
	Type type_of(std::uint32_t first, std::uint32_t end, std::size_t nested = 0) const {
		if (first >= end || nested > MOST_NESTED) {
			return Type{};
		}
		if (chain_start(end - 1, first) == first) {
			return chain_type(first, end, nested);
		}
		std::uint32_t cast = NOT_FOUND;
		bool value = false;
		// Whether an operator between two operands, or one that compares, takes and gives no text.
		bool number = false;
		bool percent = false;
		bool adds = false;
		for (std::uint32_t at = first; at < end; ++at) {
			const Token &here = token(at);
			if (opens_bracket(here) && matches_[at] != NOT_FOUND) {
				at = matches_[at];
			} else if (is_keyword(at, end, "as")) {
				cast = at + 1;
			} else if (here.kind == TokenKind::KEYWORD) {
				if (!is_one_of(VALUE_KEYWORDS, here.text)) {
					return Type{};
				}
				value = true;
				number = true;
			} else if (here.kind == TokenKind::OPERATOR) {
				const bool gives_value = is_one_of(VALUE_OPERATORS, here.text);
				value = value || gives_value;
				percent = percent || here.is("%");
				number = number || (gives_value && !here.is("%") && at > first && ends_operand(token(at - 1)));
				adds = adds || here.is("+");
			}
		}
		if (value) {
			// A minus before one operand says what that is, but not what a `%` makes of a text.
			return number || !percent ? A_NUMBER : A_VALUE;
		}
		if (adds) {
			return sum_type(first, end, nested);
		}
		return cast == NOT_FOUND ? Type{} : type_written(cast, end);
	}

	/// The type of the sum of the tokens from `first` up to `end`, whose only operators outside brackets are `+`: that
	/// of a part of it that is known, since `+` takes two of a kind.
	Type sum_type(std::uint32_t first, std::uint32_t end, std::size_t nested) const {
		Type sum;
		std::uint32_t start = first;
		for (std::uint32_t at = first; at <= end; ++at) {
			if (at < end && opens_bracket(token(at)) && matches_[at] != NOT_FOUND) {
				at = matches_[at];
			} else if (at == end || token(at).is("+")) {
				const Type part = type_of(start, at, nested + 1);
				if (part.is_number()) {
					return A_NUMBER;
				}
				if (part.elements) {
					sum = ANY_CONTAINER;
				} else if (part.is_value()) {
					sum = A_VALUE;
				}
				start = at + 1;
			}
		}
		return sum;
	}

	/// The type of what the member at `name` is read, written or called on, in a statement from `first`.
	Type receiver_type(std::uint32_t name, std::uint32_t first) const {
		if (name < first + 2) {
			return Type{};
		}
		const std::uint32_t start = chain_start(name - 2, first);
		return start == NOT_FOUND ? Type{} : chain_type(start, name - 1, 0);
	}

	// What the script declares.

	/// Gives each distinct name a number, from 0.
	void intern_names() {
		std::unordered_map<std::string_view, std::uint32_t> known;
		ids_.assign(tokens_.size(), NOT_FOUND);
		for (std::size_t at = 0; at < tokens_.size(); ++at) {
			if (tokens_[at].kind == TokenKind::NAME) {
				const std::uint32_t next = static_cast<std::uint32_t>(known.size());
				const auto [found, added] = known.try_emplace(tokens_[at].text, next);
				ids_[at] = found->second;
				if (added) {
					names_.push_back(tokens_[at].text);
				}
			}
		}
		locals_.resize(known.size());
	}

	/// Gives each inner class its owner number, in the order that `read_declarations` meets them, by its name: 0 for a
	/// name that two of them have. Finds the names of the enumerations too, and the constants of those with no name.
	void number_classes() {
		std::uint32_t owner = 0;
		const std::uint32_t count = static_cast<std::uint32_t>(statements_.size());
		for (std::uint32_t index = 0; index < count;) {
			const Statement &statement = statements_[index];
			std::uint32_t head = head_of(statement);
			if (is_keyword(head, statement.end, "static")) {
				++head;
			}
			if (is_keyword(head, statement.end, "class") && is_name(head + 1, statement.end)) {
				++owner;
				const auto known = classes_.try_emplace(token(head + 1).text, owner);
				if (!known.second) {
					known.first->second = 0;
				}
				++index;
			} else {
				if (is_keyword(head, statement.end, "enum")) {
					read_enumeration(head + 1, statement.end);
				}
				index = std::max(statement.block_end, index + 1);
			}
		}
	}

	void read_enumeration(std::uint32_t at, std::uint32_t end) {
		if (is_name(at, end)) {
			enums_.insert(token(at).text);
			return;
		}
		for (; at < end; ++at) {
			if (is_name(at, end) && (token(at - 1).is("{") || token(at - 1).is(","))) {
				enums_.insert(token(at).text);
			}
		}
	}

	/// The declaration whose name is at `name`, in a statement or a parameter that ends at `end`.
	Declaration declaration_at(std::uint32_t name, std::uint32_t end) const {
		Declaration out;
		Variable &variable = out.variable;
		std::uint32_t at = name + 1;
		bool inferred = false;
		if (is_at(at, end, ":=")) {
			out.value = at + 1;
			inferred = true;
		} else if (is_at(at, end, ":") && is_name(at + 1, end)) {
			const Token &type = token(at + 1);
			const bool elements = is_at(at + 2, end, "[");
			const bool holds = type.is("Array") || type.is("Dictionary");
			variable.type = type_written(at + 1, end);
			variable.untyped = type.is("Variant");
			variable.container = holds && !elements;
			variable.typed_container = (holds && elements) || type.text.starts_with("Packed");
			variable.string = type.is("String");
			while (at < end && !token(at).is("=")) {
				++at;
			}
			out.value = at + 1;
		} else {
			variable.untyped = true;
			out.value = is_at(at, end, "=") ? at + 1 : NOT_FOUND;
		}
		if (out.value >= end) {
			out.value = NOT_FOUND;
			return out;
		}
		const Token &value = token(out.value);
		const bool alone = out.value + 1 == end;
		variable.number = alone && value.kind == TokenKind::NUMBER;
		if (alone && value.kind == TokenKind::STRING) {
			variable.text = string_content(value);
		}
		if (inferred || variable.untyped) {
			const bool built = is_at(out.value + 1, end, "(");
			variable.container = value.is("[") || value.is("{") ||
					(built && (value.is("Array") || value.is("Dictionary")));
			variable.string = (value.kind == TokenKind::STRING && !value.text.starts_with('&') &&
									  !value.text.starts_with('^')) ||
					(built && value.is("str"));
			variable.typed_container = built && value.text.starts_with("Packed");
		}
		return out;
	}

	/// Reads the members, constants, functions and inner classes. Code outside a function holds no marks.
	void read_declarations() {
		struct OpenClass {
			std::uint32_t owner = 0;
			std::uint32_t end = 0;
		};
		std::vector<OpenClass> classes;
		std::vector<std::string> owners{ std::string() };
		bases_.push_back(type_named("RefCounted"));
		const std::uint32_t count = static_cast<std::uint32_t>(statements_.size());
		for (std::uint32_t index = 0; index < count;) {
			while (!classes.empty() && classes.back().end <= index) {
				classes.pop_back();
			}
			const std::uint32_t owner = classes.empty() ? 0U : classes.back().owner;
			const Statement &statement = statements_[index];
			std::uint32_t head = head_of(statement);
			const bool shared_by_all = is_keyword(head, statement.end, "static");
			if (shared_by_all) {
				++head;
			}
			if (is_keyword(head, statement.end, "class") && is_name(head + 1, statement.end)) {
				classes.push_back(OpenClass{ static_cast<std::uint32_t>(owners.size()), statement.block_end });
				owners.push_back(inner_name(owners[owner], std::string(token(head + 1).text)));
				bases_.push_back(type_named("RefCounted"));
				read_base(bases_.back(), head, statement.end);
				++index;
				continue;
			}
			if (is_keyword(head, statement.end, "extends") || is_keyword(head, statement.end, "class_name")) {
				read_base(bases_[owner], head, statement.end);
			}
			if (is_keyword(head, statement.end, "func") && is_name(head + 1, statement.end)) {
				add_function(index, head + 1, owner, owners[owner]);
			} else if (is_name(head + 1, statement.end) &&
					(is_keyword(head, statement.end, "var") || is_keyword(head, statement.end, "const"))) {
				const std::uint32_t id = ids_[head + 1];
				Variable variable = variable_at(head, statement.end).variable;
				variable.accessor = statement.opens_block || has_accessor(head + 2, statement.end);
				variable.shared_by_all = shared_by_all;
				member_statements_.push_back(FunctionPlace{ index, owner });
				members_.insert_or_assign(pair_key(owner, id), variable);
				if (infers(head + 1, statement.end, variable.constant)) {
					inferred_.push_back(InferredMember{ pair_key(owner, id), owner, head + 1, statement.end });
				}
				if (!variable.constant) {
					member_names_.insert(id);
				}
			}
			// The rest of the block is a function's body, or a property's accessors.
			index = std::max(statement.block_end, index + 1);
		}
	}

	/// Whether the tokens from `at` up to `end`, of a member's declaration, give it a `set` or a `get`.
	bool has_accessor(std::uint32_t at, std::uint32_t end) const {
		for (; at < end; ++at) {
			if (opens_bracket(token(at)) && matches_[at] != NOT_FOUND) {
				at = matches_[at];
			} else if ((token(at).is("set") || token(at).is("get")) && (token(at - 1).is(":") || token(at - 1).is(",")) &&
					(is_at(at + 1, end, "=") || is_at(at + 1, end, "(") || is_at(at + 1, end, ":"))) {
				return true;
			}
		}
		return false;
	}

	/// Sets `base` to the class that the tokens from `at` say a class extends, where they do.
	void read_base(Type &base, std::uint32_t at, std::uint32_t end) const {
		while (at < end && !is_keyword(at, end, "extends")) {
			++at;
		}
		if (at < end) {
			base = class_written(at + 1, end);
		}
	}

	/// Whether the type of the variable declared at `name` is its value's.
	bool infers(std::uint32_t name, std::uint32_t end, bool constant) const {
		return is_at(name + 1, end, ":=") || (constant && is_at(name + 1, end, "="));
	}

	/// The type of the value of the variable declared at `name`, in tokens up to `end`, which may end with the `:` of a
	/// property.
	Type inferred_type(std::uint32_t name, std::uint32_t end) const {
		return type_of(name + 2, token(end - 1).is(":") ? end - 1 : end);
	}

	/// Takes back what the first value of an untyped variable says of it, where it may be given another: the name is
	/// given one, a text of the script is the name, or `open` says that others may do so.
	void settle_untyped(Variable &variable, std::uint32_t id, bool open) const {
		if (variable.untyped && (open || facts_.is_reassigned(id) || facts_.is_in_text(id))) {
			variable.container = false;
			variable.typed_container = false;
			variable.string = false;
			variable.number = false;
		}
	}

	void settle_members() {
		for (auto &[key, variable] : members_) {
			const std::uint32_t id = static_cast<std::uint32_t>(key & 0xFFFFFFFFU);
			settle_untyped(variable, id, !names_[id].starts_with('_'));
		}
	}

	/// Works out the types of the members that are inferred, once every declaration is known. One whose value names a
	/// later member that is itself inferred stays unknown.
	void infer_members() {
		for (const InferredMember &member : inferred_) {
			owner_ = member.owner;
			members_[member.key].type = inferred_type(member.name, member.end);
		}
	}

	/// The declaration of the statement whose `var` or `const` is at `head`. A constant always has its value's type.
	Declaration variable_at(std::uint32_t head, std::uint32_t end) const {
		Declaration out = declaration_at(head + 1, end);
		out.variable.constant = token(head).is("const");
		out.variable.untyped = out.variable.untyped && !out.variable.constant;
		out.variable.preloaded = out.variable.constant && out.value != NOT_FOUND && token(out.value).is("preload");
		return out;
	}

	/// An inner class's name with those it is in, those left out where deep nesting would make it long.
	static std::string inner_name(const std::string &outer, const std::string &name) {
		constexpr std::size_t LONGEST = 256;
		return outer.empty() || outer.size() + name.size() > LONGEST ? name : outer + "." + name;
	}

	void add_function(std::uint32_t statement, std::uint32_t name, std::uint32_t owner, const std::string &owner_name) {
		const std::uint32_t index = static_cast<std::uint32_t>(bodies_.size());
		const Statement &header = statements_[statement];
		ScriptFunction function;
		function.name = token(name).text;
		function.owner = owner_name;
		function.lines = LineRange{ header.line, statements_[header.block_end - 1].last_line };
		function.per_frame_root = is_one_of(PER_FRAME_ROOTS, function.name);
		out_.functions_.push_back(std::move(function));
		std::uint32_t arrow = name;
		while (arrow < header.end && !token(arrow).is("->")) {
			++arrow;
		}
		returns_.push_back(type_written(arrow + 1, header.end));
		const std::uint32_t given = arrow + 1;
		gives_plain_.push_back(given >= header.end ||
				((token(given).is("Array") || token(given).is("Dictionary") || token(given).is("Variant")) &&
						!is_at(given + 1, header.end, "[")));
		bodies_.push_back(FunctionPlace{ statement, owner });
		by_owner_.try_emplace(pair_key(owner, ids_[name]), index);
		if (token(name).is("_init")) {
			init_id_ = ids_[name];
		}
	}

	// One function.

	void read_function(std::uint32_t index) {
		function_ = index;
		owner_ = bodies_[index].owner;
		draws_ = out_.functions_[index].name == "_draw";
		const std::uint32_t header = bodies_[index].statement;
		const std::uint32_t end = statements_[header].block_end;
		statement_ = header;
		declare_parameters(head_of(statements_[header]), statements_[header].end, end, NOT_FOUND);
		for (std::uint32_t at = header + 1; at < end; ++at) {
			while (!open_loops_.empty() && open_loops_.back().end <= at) {
				close_loop();
			}
			end_locals(at);
			read_statement(at);
		}
		while (!open_loops_.empty()) {
			close_loop();
		}
		end_locals(NOT_FOUND);
		for (const OpenScope &open : open_scopes_) {
			ScopeSite &site = out_.scopes_[open.site];
			site.closed = open.early_end != 0;
			site.end = open.early;
			site.lines.last = site.closed ? open.early_end : out_.functions_[index].lines.last;
		}
		open_scopes_.clear();
	}

	/// Declares the local at `name`, whose value is of the tokens from `value` up to `value_end`, until the statement
	/// `until`, or the token `until_token` of the one being read. It hides what its name stood for till then.
	Local &declare(std::uint32_t name, const Variable &variable, LocalKind kind, bool in_loop, std::uint32_t value,
			std::uint32_t value_end, std::uint32_t until, std::uint32_t until_token = NOT_FOUND) {
		Local local;
		local.variable = variable;
		local.function = function_;
		local.kind = kind;
		local.in_loop = in_loop;
		local.statement = statement_;
		local.value = value;
		local.value_end = value_end;
		const std::uint32_t id = ids_[name];
		hidden_.push_back(Hidden{ id, until, until_token, locals_[id] });
		locals_[id] = local;
		return locals_[id];
	}

	/// Gives each name back what it stood for before the locals that end by the statement `statement`, and by the token
	/// `at` of the one before it.
	void end_locals(std::uint32_t statement, std::uint32_t at = 0) {
		while (!hidden_.empty() && (hidden_.back().statement <= statement || hidden_.back().token <= at)) {
			locals_[hidden_.back().id] = hidden_.back().before;
			hidden_.pop_back();
		}
	}

	/// Declares the parameters of the function or lambda whose `func` (or `static func`) is at `from`. A lambda as a
	/// default value ends the list, so that lambdas inside lambdas are each read once.
	void declare_parameters(
			std::uint32_t from, std::uint32_t end, std::uint32_t until, std::uint32_t until_token) {
		std::uint32_t at = from;
		while (at < end && !token(at).is("(") && !token(at).is(":")) {
			++at;
		}
		if (!is_at(at, end, "(")) {
			return;
		}
		const bool steps = is_before(at, 1, from, "_process") || is_before(at, 1, from, "_physics_process");
		std::uint32_t depth = 0;
		std::uint32_t start = at + 1;
		bool is_first = true;
		for (; at < end; ++at) {
			const bool closes = closes_bracket(token(at));
			const bool is_last = is_keyword(at, end, "func") || (closes && depth == 1);
			if (is_last || (depth == 1 && token(at).is(","))) {
				if (is_at(start, at, "...")) {
					++start;
				}
				if (is_name(start, at)) {
					Variable variable = declaration_at(start, at).variable;
					if (infers(start, at, false)) {
						variable.type = inferred_type(start, at);
					}
					// Its caller gives it its value.
					settle_untyped(variable, ids_[start], true);
					declare(start, variable, LocalKind::PARAMETER, false, NOT_FOUND, NOT_FOUND, until, until_token).delta =
							steps && is_first;
				}
				start = at + 1;
				is_first = false;
			}
			if (is_last) {
				return;
			}
			if (opens_bracket(token(at))) {
				++depth;
			} else if (closes) {
				--depth;
			}
		}
	}

	/// The variable that the token at `at` names, if the script declares it.
	Found find(std::uint32_t at, std::uint32_t first) const {
		const std::uint32_t id = ids_[at];
		Found out;
		if (!is_own(at, first) && locals_[id].function == function_) {
			out.local = &locals_[id];
			out.variable = &out.local->variable;
			out.key = LOCAL_KEY | pair_key(function_, id);
			return out;
		}
		auto [member, owner] = member_in(owner_, id);
		if (member == nullptr && owner_ != 0) {
			// An inner class sees the script's constants, not its members.
			std::tie(member, owner) = member_in(0, id);
			if (member != nullptr && !member->constant) {
				member = nullptr;
			}
		}
		if (member != nullptr) {
			out.variable = member;
			out.owner = owner;
			out.key = pair_key(owner, id);
		}
		return out;
	}

	/// The property that an assignment writes, whose operator is at `op`: the last one on an object rather than on a
	/// value, or `NOT_FOUND` where what it writes is a variable, an element or a part of one.
	std::uint32_t written_property(std::uint32_t head, std::uint32_t op) const {
		std::uint32_t at = op;
		std::uint32_t last = NOT_FOUND;
		for (std::size_t link = 0; link < MOST_LINKS && at > head; ++link) {
			--at;
			if (token(at).is("]") && matches_[at] != NOT_FOUND && matches_[at] > head) {
				at = matches_[at];
				continue;
			}
			if (!is_name(at, op) || !is_before(at, 1, head, ".") || is_own(at, head)) {
				return NOT_FOUND;
			}
			last = at;
			if (!receiver_type(at, head).is_value()) {
				return at;
			}
			--at;
		}
		return last;
	}

	Assignment assignment_of(const Statement &statement) const {
		Assignment out;
		if (statement.continuation) {
			return out;
		}
		const std::uint32_t end = statement.end;
		const std::uint32_t head = head_of(statement);
		const std::uint32_t base = is_at(head, end, "self") && is_at(head + 1, end, ".") ? head + 2 : head;
		std::uint32_t depth = 0;
		for (std::uint32_t at = head; at < end; ++at) {
			const Token &here = token(at);
			if (opens_bracket(here)) {
				++depth;
			} else if (closes_bracket(here)) {
				depth -= depth > 0 ? 1U : 0U;
			} else if (depth > 0) {
				continue;
			} else if (here.kind == TokenKind::KEYWORD) {
				return Assignment();
			} else if (here.kind == TokenKind::OPERATOR && is_one_of(ASSIGNMENTS, here.text)) {
				out.op = at;
				if (is_name(base, at) && !is_at(base + 1, at, "(")) {
					out.base = base;
				}
				out.member = written_property(head, at);
				return out;
			} else if (at != base && is_name(at, end) && is_before(at, 1, head, ".") && !is_at(at + 1, end, "(") &&
					!member_names_.contains(ids_[at])) {
				if (out.property == NOT_FOUND && is_one_of(TRANSFORM_PROPERTIES, here.text)) {
					out.property = at;
				}
				out.foreign = out.foreign || !is_one_of(VALUE_PARTS, here.text);
			}
		}
		return Assignment();
	}

	// One statement.

	void add_event(Event event, std::uint32_t line) {
		out_.events_.push_back(StaticRead::EventAt{ line, event, !open_loops_.empty() });
	}

	/// Counts `event` for `mark` where `proven` holds all that the mark needs (`MARK_NEEDS`), beside whether the hot
	/// path runs it. True where it does.
	bool count_proven(Event event, Mark mark, Conditions proven, std::uint32_t line) {
		if (!is_proven(mark, proven | runs())) {
			return false;
		}
		add_event(event, line);
		return true;
	}

	/// Whether what is read is the hot path's own to run.
	Conditions runs() const { return when(Condition::RUNS, !in_lambda_); }

	/// Counts a call into the engine; in a lambda, which something may run in a loop, it only may be one.
	void add_engine_call(std::uint32_t line) {
		if (!count_proven(Event::ENGINE_CALL, Mark::ENGINE_CALL_SHARE, when(Condition::OF_ENGINE), line)) {
			add_event(Event::ACCESS, line);
		}
	}

	/// Counts an operation that no mark is of, where the hot path runs it.
	void add_operation(Event event, std::uint32_t line) {
		if (!in_lambda_) {
			add_event(event, line);
		}
	}

	/// Whether the statement is an arm of a `match`.
	bool is_arm(const Statement &statement) const {
		if (!statement.opens_block || statement.continuation || statement.parent == NO_STATEMENT) {
			return false;
		}
		const Statement &parent = statements_[statement.parent];
		return is_keyword(head_of(parent), parent.end, "match");
	}

	void read_statement(std::uint32_t index) {
		statement_ = index;
		const Statement &statement = statements_[index];
		const std::uint32_t end = statement.end;
		const std::uint32_t head = head_of(statement);
		std::uint32_t from = head;
		std::uint32_t declared = NOT_FOUND;
		OpenLoop loop;
		loop.statement = index;
		in_lambda_ = facts_.in_lambda(head);
		is_arm_ = is_arm(statement);
		if (is_arm_) {
			count_proven(Event::BRANCH, Mark::BRANCH_SHARE, 0U, statement.line);
		}
		if (is_keyword(head, end, "for")) {
			from = read_for(statement, head, loop);
		} else if (is_keyword(head, end, "while")) {
			loop.end = facts_.whole_end(index);
			add_loop(statement, head + 1, loop.end);
			open_loops_.push_back(std::move(loop));
		} else if ((is_keyword(head, end, "var") || is_keyword(head, end, "const")) && is_name(head + 1, end)) {
			declared = head + 1;
			Declaration declaration = variable_at(head, end);
			settle_untyped(declaration.variable, ids_[declared], false);
			if (infers(declared, end, declaration.variable.constant)) {
				declaration.variable.type = inferred_type(declared, end);
			}
			// One that an arm's pattern binds stands for the arm.
			const std::uint32_t block = is_arm_ || statement.parent == NO_STATEMENT ?
					statement.block_end :
					statements_[statement.parent].block_end;
			declare(declared, declaration.variable, LocalKind::LOCAL, !open_loops_.empty(), declaration.value, end, block);
		} else if (is_keyword(head, end, "return") && head + 1 < end) {
			add_event(Event::RETURN_VALUE, statement.line);
		}

		const Assignment assignment = assignment_of(statement);
		read_time_step(statement, head, assignment);
		scan(statement, from, declared, assignment);

		if (loop.is_for) {
			open_loops_.push_back(std::move(loop));
		}
	}

	void add_loop(const Statement &statement, std::uint32_t iterated, std::uint32_t end) {
		add_event(Event::LOOP, statement.line);
		ScriptLoop loop;
		loop.lines = LineRange{ statement.line, statements_[end - 1].last_line };
		loop.function = function_;
		loop.depth = static_cast<std::uint32_t>(open_loops_.size()) + 1;
		loop.iterated = source_of(iterated, statement.opens_block ? statement.end - 1 : statement.end);
		out_.loops_.push_back(std::move(loop));
	}

	void close_loop() {
		OpenLoop &loop = open_loops_.back();
		if (loop.writes_node && loop.places_by_time && !loop.timed.empty()) {
			pending_places_.push_back(PendingPlace{ loop.placed, loop.proven, std::move(loop.timed) });
		}
		open_loops_.pop_back();
	}

	/// Reads a `for`'s line into `loop`, and gives the place where what it runs over starts.
	std::uint32_t read_for(const Statement &statement, std::uint32_t head, OpenLoop &loop) {
		const std::uint32_t end = statement.opens_block ? statement.end - 1 : statement.end;
		std::uint32_t in = head;
		while (in < end && !is_keyword(in, end, "in")) {
			++in;
		}
		const std::uint32_t from = std::min(in + 1, end);
		loop.is_for = true;
		loop.end = facts_.whole_end(statement_);
		loop.over = Range{ from, end };
		add_loop(statement, from, loop.end);
		find_list(loop);
		if (is_name(head + 1, in)) {
			const Type over = type_of(from, end);
			Variable variable;
			if (is_at(head + 2, in, ":")) {
				variable = declaration_at(head + 1, in).variable;
			} else {
				const std::uint32_t name = is_at(from, end, "self") && is_at(from + 1, end, ".") ? from + 2 : from;
				if (name + 1 == end && is_name(name, end)) {
					const Found found = find(name, from);
					variable.untyped =
							found.variable != nullptr && (found.variable->untyped || found.variable->container);
				}
				variable.type = element_of(over, true);
			}
			declare(head + 1, variable, LocalKind::LOOP, true, from, end, loop.end).counts =
					over.is_number() || (is_at(from, end, "range") && is_at(from + 1, end, "("));
		}
		read_nested_loop(statement, loop);
		return from;
	}

	/// Counts the loop where it runs over the list of a loop around it (`Mark::NESTED_SAME`).
	void read_nested_loop(const Statement &statement, const OpenLoop &loop) {
		if (loop.list_name == NOT_FOUND) {
			return;
		}
		const LoopExits own = facts_.exits_of(statement_);
		bool whole = !own.breaks && !own.leaves;
		std::uint32_t parent = statement.parent;
		std::size_t looked = 0;
		for (auto outer = open_loops_.rbegin(); outer != open_loops_.rend() && looked < OUTER_LOOPS; ++outer, ++looked) {
			const LoopExits exits = facts_.exits_of(outer->statement);
			whole = whole && outer->is_for && parent == outer->statement && !exits.breaks && !exits.continues &&
					!exits.leaves;
			parent = statements_[outer->statement].parent;
			if (outer->list_name == NOT_FOUND || outer->list != loop.list) {
				continue;
			}
			const std::uint32_t first = statements_[outer->statement].first;
			const std::uint32_t last = statements_[outer->end - 1].end;
			const Conditions proven = when(Condition::SAME_LIST) | when(Condition::RUNS_WHOLE, whole) |
					when(Condition::KEEPS_LIST, !facts_.is_reassigned_between(loop.list_name, first, last));
			const bool local = (loop.list & LOCAL_KEY) != 0;
			if (count_proven(Event::NESTED_SAME, Mark::NESTED_SAME, proven, statement.line) && !local &&
					(facts_.is_reassigned_later(loop.list_name) || !names_[loop.list_name].starts_with('_'))) {
				// Whatever a call in the loop runs may give the variable another list.
				pending_loops_.push_back(PendingLoop{ static_cast<std::uint32_t>(out_.events_.size() - 1),
						LineRange{ statements_[outer->statement].line, statements_[outer->end - 1].last_line } });
			}
			return;
		}
	}

	/// The arguments of the call whose bracket is at `open`.
	std::vector<Range> arguments_of(std::uint32_t open, std::uint32_t end) const {
		std::vector<Range> arguments;
		const std::uint32_t close = std::min(matches_[open], end);
		std::uint32_t start = open + 1;
		for (std::uint32_t at = start; at <= close && start < close; ++at) {
			if (at < close && opens_bracket(token(at)) && matches_[at] < close) {
				at = matches_[at];
			} else if (at == close || token(at).is(",")) {
				arguments.push_back(Range{ start, at });
				start = at + 1;
			}
		}
		return arguments;
	}

	/// Whether a `range` that starts at the tokens `start` leaves out no more than what the loops around it are past: it
	/// starts at a number, at a loop's variable or a number past one.
	bool starts_beside(Range start) const {
		if (start.end == start.first + 1 && token(start.first).kind == TokenKind::NUMBER) {
			return true;
		}
		const bool past = start.end == start.first + 3 && token(start.first + 1).is("+") &&
				token(start.first + 2).kind == TokenKind::NUMBER;
		return (past || start.end == start.first + 1) && is_loop_variable(start.first, start.first, start.end);
	}

	/// Finds the variable whose elements `loop` runs over, or whose size it counts up to (`Mark::NESTED_SAME`).
	void find_list(OpenLoop &loop) const {
		std::uint32_t first = loop.over.first;
		std::uint32_t end = loop.over.end;
		if (is_at(first, end, "range") && is_at(first + 1, end, "(") && past_brackets(first + 1, end) == end) {
			const std::vector<Range> arguments = arguments_of(first + 1, end);
			if (arguments.empty() || arguments.size() > 2 || (arguments.size() == 2 && !starts_beside(arguments[0]))) {
				return;
			}
			first = arguments.back().first;
			end = arguments.back().end;
		}
		if (end >= first + 3 && token(end - 1).is("1") && token(end - 2).is("-")) {
			end -= 2;
		}
		if (is_at(first, end, "len") && is_at(first + 1, end, "(") && past_brackets(first + 1, end) == end) {
			first += 2;
			--end;
		}
		if (end >= first + 5 && token(end - 1).is(")") && token(end - 2).is("(") && token(end - 4).is(".") &&
				(token(end - 3).is("size") || token(end - 3).is("keys") || token(end - 3).is("values"))) {
			end -= 4;
		}
		const std::uint32_t name = is_at(first, end, "self") && is_at(first + 1, end, ".") ? first + 2 : first;
		if (name + 1 != end || !is_name(name, end)) {
			return;
		}
		const Found found = find(name, first);
		if (found.variable != nullptr && !found.variable->accessor && variable_type(*found.variable).elements) {
			loop.list = found.key;
			loop.list_name = ids_[name];
		}
	}

	// Which element a statement works on.

	/// Whether the name at `at` is the variable of a loop around it, which nothing gives another value.
	bool is_loop_variable(std::uint32_t at, std::uint32_t first, std::uint32_t end) const {
		if (!is_mention(at, first, end)) {
			return false;
		}
		const Found found = find(at, first);
		return found.local != nullptr && found.local->kind == LocalKind::LOOP &&
				!facts_.is_reassigned_in(function_, ids_[at]);
	}

	/// Whether the tokens `of` are one element of a loop around them: the loop's variable, a variable of the script
	/// indexed by it, or a local declared in the loop as either.
	bool is_element(Range of, std::size_t nested = 0) const {
		if (nested > MOST_NESTED || of.first >= of.end) {
			return false;
		}
		if (of.end >= of.first + 3 && is_keyword(of.end - 2, of.end, "as")) {
			of.end -= 2;
		}
		if (of.end == of.first + 1) {
			if (!is_name(of.first, of.end)) {
				return false;
			}
			const Local *local = find(of.first, of.first).local;
			if (local == nullptr || facts_.is_reassigned_in(function_, ids_[of.first])) {
				return false;
			}
			return local->kind == LocalKind::LOOP ||
					(local->kind == LocalKind::LOCAL && local->in_loop && local->value != NOT_FOUND &&
							is_element(Range{ local->value, local->value_end }, nested + 1));
		}
		const std::uint32_t open = matches_[of.end - 1];
		if (!token(of.end - 1).is("]") || open == NOT_FOUND || open <= of.first || open + 3 != of.end ||
				!is_loop_variable(open + 1, open + 1, open + 2)) {
			return false;
		}
		const std::uint32_t name = open - 1;
		return is_mention(name, of.first, open) && (name == of.first || is_own(name, of.first)) &&
				(name == of.first || name == of.first + 2) && find(name, of.first).variable != nullptr;
	}

	/// Whether the tokens `of` name the variable of a loop around them, by themselves or by a local declared in the
	/// loop; where `counting`, one that counts up to a number. `left` is how many tokens may be looked at.
	bool names_loop(Range of, bool counting, std::uint32_t &left) const {
		for (std::uint32_t at = of.first; at < of.end && left > 0; ++at, --left) {
			if (!is_mention(at, of.first, of.end)) {
				continue;
			}
			const Local *local = find(at, of.first).local;
			if (local == nullptr || facts_.is_reassigned_in(function_, ids_[at])) {
				continue;
			}
			if (local->kind == LocalKind::LOOP) {
				if (!counting || local->counts) {
					return true;
				}
			} else if (local->kind == LocalKind::LOCAL && local->in_loop && local->value != NOT_FOUND &&
					local->value_end <= of.first) {
				--left;
				if (names_loop(Range{ local->value, local->value_end }, counting, left)) {
					return true;
				}
			}
		}
		return false;
	}

	bool names_loop(Range of, bool counting) const {
		std::uint32_t left = MOST_STEP_TOKENS;
		return names_loop(of, counting, left);
	}

	// What never changes, and what changes with the time alone.

	/// The amount that the `=` of `assignment` adds to what it writes to, or takes from it, and that alone but for a
	/// wrap around it: the places of its tokens, empty where the value is anything else. `range` takes the tokens that
	/// say what a wrap keeps it in.
	Range added_amount(std::uint32_t head, std::uint32_t end, const Assignment &assignment, Range &range) const {
		std::uint32_t at = assignment.op + 1;
		range = Range{ end, end };
		if (is_name(at, end) && is_one_of(WRAPS, token(at).text) && is_at(at + 1, end, "(") &&
				past_brackets(at + 1, end) == end && own_callee(at, at).function == NOT_FOUND) {
			const std::vector<Range> arguments = arguments_of(at + 1, end);
			if (arguments.size() < 2) {
				return Range{};
			}
			range = Range{ arguments[1].first, end - 1 };
			at = arguments[0].first;
			end = arguments[0].end;
		}
		if (assignment.base > head && is_at(at, end, "self") && is_at(at + 1, end, ".")) {
			at += 2;
		}
		for (std::uint32_t target = assignment.base; target < assignment.op; ++target, ++at) {
			if (!is_at(at, end, token(target).text)) {
				return Range{};
			}
		}
		if (!is_at(at, end, "+") && !is_at(at, end, "-")) {
			return Range{};
		}
		return Range{ at + 1, end };
	}

	/// Counts the statement where it steps a value that is a function of time (`Mark::TIME_STEPPED`).
	void read_time_step(const Statement &statement, std::uint32_t head, const Assignment &assignment) {
		if (assignment.base == NOT_FOUND || in_lambda_ || !is_one_of(FRAME_FUNCTIONS, out_.functions_[function_].name)) {
			return;
		}
		const Token &op = token(assignment.op);
		if (!op.is("=") && !op.is("+=") && !op.is("-=")) {
			return;
		}
		const std::uint32_t id = ids_[assignment.base];
		const Conditions proven = when(Condition::OWN_VARIABLE, writes_own_variable(head, assignment)) |
				when(Condition::ONLY_WRITER,
						facts_.later_writes(id) == 1 && !facts_.is_in_text(id) && !facts_.writes_unknown_names()) |
				when(Condition::EACH_FRAME, runs_each_frame(statement)) |
				when(Condition::STEADY_RATE, steps_steadily(head, statement.end, assignment));
		if (count_proven(Event::TIME_STEP, Mark::TIME_STEPPED, proven, statement.line)) {
			timed_.insert(id);
		}
	}

	/// Whether the assignment writes a variable that is this class's alone: `Condition::OWN_VARIABLE`. An index in it
	/// never changes for the same turn of its loops.
	bool writes_own_variable(std::uint32_t head, const Assignment &assignment) const {
		const Found found = find(assignment.base, head);
		if (!is_private(found, assignment.base)) {
			return false;
		}
		std::uint32_t at = assignment.base + 1;
		if (is_at(at, assignment.op, "[") && matches_[at] != NOT_FOUND) {
			const Type type = variable_type(*found.variable);
			Rests rests = rests_here();
			if (!type.elements || !type.number || facts_.may_be_shared(ids_[assignment.base]) ||
					!is_steady(Range{ at + 1, matches_[at] }, rests)) {
				return false;
			}
			at = matches_[at] + 1;
		}
		for (; at < assignment.op; at += 2) {
			if (!token(at).is(".") || !is_name(at + 1, assignment.op) || !receiver_type(at + 1, head).is_number()) {
				return false;
			}
		}
		return true;
	}

	/// Whether the variable at `at` is a member of a class of the script that nothing else is meant to write, and whose
	/// reads and writes run no code.
	bool is_private(const Found &found, std::uint32_t at) const {
		return found.variable != nullptr && found.local == nullptr && !found.variable->constant &&
				!found.variable->accessor && !found.variable->shared_by_all && token(at).text.starts_with('_');
	}

	/// `Condition::EACH_FRAME`, for a statement of the function being read.
	bool runs_each_frame(const Statement &statement) const {
		const Type &base = bases_[owner_];
		if (open_loops_.size() > OUTER_LOOPS || (base.is_object_of(TypeKind::ENGINE) && !is_node(base)) ||
				facts_.first_exit(function_) <= statement_ ||
				facts_.mentions(out_.functions_[function_].name) ||
				std::any_of(FRAME_STOPS.begin(), FRAME_STOPS.end(),
						[this](std::string_view name) { return facts_.mentions(name); })) {
			return false;
		}
		std::uint32_t parent = statement.parent;
		for (auto loop = open_loops_.rbegin(); loop != open_loops_.rend(); ++loop) {
			const LoopExits exits = facts_.exits_of(loop->statement);
			Rests rests = rests_here();
			if (!loop->is_for || parent != loop->statement || exits.breaks || exits.continues || exits.leaves ||
					!is_steady(loop->over, rests)) {
				return false;
			}
			parent = statements_[parent].parent;
		}
		return parent == bodies_[function_].statement;
	}

	/// `Condition::STEADY_RATE`.
	bool steps_steadily(std::uint32_t head, std::uint32_t end, const Assignment &assignment) const {
		Range amount{ assignment.op + 1, end };
		if (token(assignment.op).is("=")) {
			Range wrap;
			amount = added_amount(head, end, assignment, wrap);
			Rests rests = rests_here();
			if (!is_steady(wrap, rests)) {
				return false;
			}
		}
		Rests rests = rests_here();
		return is_time_amount(amount, rests);
	}

	Rests rests_here() const {
		Rests rests;
		rests.before = statement_;
		return rests;
	}

	/// Whether the tokens `of` are the frame's delta, once, times or over factors that never change.
	bool is_time_amount(Range of, Rests &rests) const {
		if (of.first < of.end && token(of.first).is("(") && matches_[of.first] == of.end - 1) {
			of = Range{ of.first + 1, of.end - 1 };
		}
		bool has_delta = false;
		bool divides = false;
		std::uint32_t start = of.first;
		for (std::uint32_t at = of.first; at <= of.end; ++at) {
			if (rests.tokens_left == 0) {
				return false;
			}
			--rests.tokens_left;
			if (at < of.end && opens_bracket(token(at)) && matches_[at] != NOT_FOUND) {
				at = matches_[at];
				continue;
			}
			if (at == of.end || token(at).is("*") || token(at).is("/")) {
				const Range factor{ start, at };
				if (factor.first >= factor.end) {
					return false;
				}
				if (is_delta(factor, rests)) {
					if (has_delta || divides) {
						return false;
					}
					has_delta = true;
				} else if (!is_steady(factor, rests)) {
					return false;
				}
				divides = at < of.end && token(at).is("/");
				start = at + 1;
			} else if (at == start && token(at).is("-")) {
				++start;
			} else if (token(at).kind == TokenKind::KEYWORD ||
					(token(at).kind == TokenKind::OPERATOR && !token(at).is("."))) {
				return false;
			}
		}
		return has_delta;
	}

	/// Whether the tokens `of` are the frame's delta, or a local or brackets that hold an amount of the time.
	bool is_delta(Range of, Rests &rests) const {
		if (token(of.first).is("(")) {
			return matches_[of.first] == of.end - 1 && is_time_amount(of, rests);
		}
		if (!is_name(of.first, of.end)) {
			return false;
		}
		if (is_at(of.first + 1, of.end, "(")) {
			return of.end == of.first + 3 && is_one_of(DELTA_CALLS, token(of.first).text) &&
					own_callee(of.first, of.first).engine;
		}
		const Local *local = of.end == of.first + 1 ? find(of.first, of.first).local : nullptr;
		if (local == nullptr || facts_.is_written_in(function_, ids_[of.first]) || local->statement >= rests.before) {
			return false;
		}
		if (local->delta) {
			return true;
		}
		if (local->kind != LocalKind::LOCAL || local->value == NOT_FOUND) {
			return false;
		}
		const std::uint32_t before = std::exchange(rests.before, local->statement);
		const bool amount = is_time_amount(Range{ local->value, local->value_end }, rests);
		rests.before = before;
		return amount;
	}

	/// Whether each thing that the tokens `of` name is known never to change once the script's setup has run, for the
	/// same turn of the loops around them: numbers, constants, members that only the setup writes, locals and loop
	/// variables whose value rests on those, and what a maths function, a constructor or a value's method makes of
	/// them. Where `rests` allows the time, a member that a step may make a function of it too. What is not known for
	/// one of them is none.
	bool is_steady(Range of, Rests &rests) const {
		for (std::uint32_t at = of.first; at < of.end; ++at) {
			if (rests.tokens_left == 0) {
				return false;
			}
			--rests.tokens_left;
			const Token &here = token(at);
			if (here.kind == TokenKind::KEYWORD || here.kind == TokenKind::NODE_PATH) {
				return false;
			}
			if (here.kind != TokenKind::NAME || (here.is("self") && is_at(at + 1, of.end, "."))) {
				continue;
			}
			if (is_at(at + 1, of.end, "(")) {
				if (!is_steady_call(at, of.first)) {
					return false;
				}
			} else if (!is_mention(at, of.first, of.end)) {
				if (!receiver_type(at, of.first).is_value()) {
					return false;
				}
			} else if (!is_steady_variable(at, of, rests)) {
				return false;
			}
		}
		return true;
	}

	/// Whether the call at `at` gives the same for the same arguments: a maths function's, a constructor's or a value's.
	bool is_steady_call(std::uint32_t at, std::uint32_t first) const {
		const std::string_view name = token(at).text;
		if (is_before(at, 1, first, ".")) {
			return !is_own(at, first) && is_value_method(name) && name != "pick_random" && !is_one_of(DISPATCHES, name) &&
					!is_one_of(ELEMENT_DISPATCHES, name) && !is_one_of(GROWING_METHODS, name) &&
					!is_one_of(CHANGING_METHODS, name) && receiver_type(at, first).is_value();
		}
		return own_callee(at, first).function == NOT_FOUND &&
				(is_maths_function(name) || is_value_type(name) || is_one_of(NUMBER_TYPES, name) || name == "len" ||
						name == "range");
	}

	/// Whether the variable at `at`, in the tokens `of`, never changes (`is_steady`).
	bool is_steady_variable(std::uint32_t at, Range of, Rests &rests) const {
		const std::uint32_t id = ids_[at];
		const std::string_view text = token(at).text;
		const Found found = find(at, of.first);
		if (found.variable == nullptr) {
			// Any other name is a variable or a constant of what the script extends, or another script's.
			return is_one_of(NUMBER_NAMES, text) || text == "true" || text == "false" ||
					(is_value_type(text) && is_at(at + 1, of.end, "."));
		}
		if (found.variable->constant) {
			return true;
		}
		if (found.local != nullptr) {
			return is_steady_local(*found.local, id, rests);
		}
		if (!is_private(found, at) || facts_.is_in_text(id) || facts_.writes_unknown_names()) {
			return false;
		}
		const Type type = variable_type(*found.variable);
		if (type.elements && (facts_.may_be_shared(id) || !is_steady_mention(at, of, type))) {
			return false;
		}
		if (!type.elements && !type.number) {
			return false;
		}
		// A write to an element of an array leaves its size, which nothing else here changes; one to a dictionary's may
		// add a key, and what an untyped variable holds may be one.
		const bool sized = found.variable->type.elements && !type.keyed && !is_at(at + 1, of.end, "[") && at + 1 < of.end;
		if (sized || facts_.later_writes(id) == 0) {
			return true;
		}
		if (rests.allows_time) {
			rests.timed.push_back(id);
		}
		return rests.allows_time;
	}

	/// Whether the container at `at`, in the tokens `of`, is read for its size, for one of its numbers, or by a loop.
	bool is_steady_mention(std::uint32_t at, Range of, const Type &type) const {
		if (is_at(at + 1, of.end, "[")) {
			return type.number && !is_at(past_brackets(at + 1, of.end), of.end, "[");
		}
		if (is_at(at + 1, of.end, ".")) {
			return is_at(at + 2, of.end, "size") || is_at(at + 2, of.end, "is_empty");
		}
		if (is_before(at, 1, of.first, "(") && is_before(at, 2, of.first, "len")) {
			return true;
		}
		return type.number && at + 1 == of.end && (at == of.first || (is_own(at, of.first) && at == of.first + 2));
	}

	bool is_steady_local(const Local &local, std::uint32_t id, Rests &rests) const {
		if (local.delta || local.value == NOT_FOUND || local.statement >= rests.before ||
				facts_.is_written_in(function_, id) ||
				(local.kind != LocalKind::LOOP && variable_type(local.variable).elements)) {
			return false;
		}
		if (std::find(rests.followed.begin(), rests.followed.end(), id) != rests.followed.end()) {
			return true;
		}
		rests.followed.push_back(id);
		const std::uint32_t before = std::exchange(rests.before, local.statement);
		const bool steady = is_steady(Range{ local.value, local.value_end }, rests);
		rests.before = before;
		return steady;
	}

	/// Whether the tokens `of` give a value that rests on the time and on what never changes. `timed` takes the
	/// variables that must be functions of the time for it.
	bool rests_on_time(Range of, std::vector<std::uint32_t> &timed) const {
		Rests rests = rests_here();
		rests.allows_time = true;
		if (of.first >= of.end || !is_steady(of, rests)) {
			return false;
		}
		timed.insert(timed.end(), rests.timed.begin(), rests.timed.end());
		return true;
	}

	/// Counts what the statement's tokens from `from` hold.
	void scan(const Statement &statement, std::uint32_t from, std::uint32_t declared, const Assignment &assignment) {
		const std::uint32_t first = statement.first;
		const std::uint32_t end = statement.end;
		const std::size_t uses_before = out_.uses_.size();
		bool draws = draws_;
		// The words of a declaration's type are no variables.
		std::uint32_t type_end = declared == NOT_FOUND ? from : declared + 1;
		while (declared != NOT_FOUND && type_end < end && !token(type_end).is("=") && !token(type_end).is(":=")) {
			++type_end;
		}
		for (std::uint32_t at = from; at < end; ++at) {
			const Token &here = token(at);
			end_locals(statement_, at);
			in_lambda_ = facts_.in_lambda(at);
			if (here.kind == TokenKind::NODE_PATH) {
				count_proven(Event::NODE_LOOKUP, Mark::NODE_LOOKUPS, when(Condition::OF_ENGINE), here.line);
				add_engine_call(here.line);
			} else if (here.kind == TokenKind::KEYWORD) {
				read_keyword(at, end);
			} else if (here.kind == TokenKind::NAME) {
				if (here.is(SCOPE_CLASS) && is_at(at + 1, end, ".") && is_at(at + 3, end, "(")) {
					const std::uint32_t past = past_brackets(at + 3, end);
					read_scope_call(statement, at + 2, past);
					at = past - 1;
				} else if (is_at(at + 1, end, "(")) {
					// A named lambda's name is no call.
					if (!is_before(at, 1, first, "func")) {
						draws = read_call(at, first, end, assignment) || draws;
					}
				} else if (is_mention(at, first, end)) {
					if (at == declared || at >= type_end) {
						read_mention(at, first, end, at == declared, assignment);
					}
				} else {
					read_property(at, first, assignment);
				}
			} else if (here.kind == TokenKind::OPERATOR) {
				if (at == assignment.op) {
					draws = read_assignment(first, end, assignment) || draws;
				}
				read_operator(at, first, end, assignment);
			}
		}
		if (draws) {
			// What only the drawing reads is no result for the script's logic.
			const auto tail = out_.uses_.begin() + static_cast<std::ptrdiff_t>(uses_before);
			out_.uses_.erase(std::remove_if(tail, out_.uses_.end(),
									 [](const StaticRead::Use &use) { return use.access == Access::READ; }),
					out_.uses_.end());
		}
	}

	void read_keyword(std::uint32_t at, std::uint32_t end) {
		const Token &here = token(at);
		if (here.is("var") && is_arm_ && is_name(at + 1, end) && at > head_of(statements_[statement_])) {
			// What a pattern binds, for its arm.
			Variable bound;
			bound.untyped = true;
			declare(at + 1, bound, LocalKind::LOCAL, !open_loops_.empty(), NOT_FOUND, NOT_FOUND,
					statements_[statement_].block_end);
		} else if (here.is("if") || here.is("elif")) {
			count_proven(Event::BRANCH, Mark::BRANCH_SHARE, 0U, here.line);
		} else if (here.is("func")) {
			// Its parameters stand till its body ends: in this statement, or in those that are its block.
			// A lambda in a lambda ends no later than that one, which is looked for once.
			if (at >= lambda_end_) {
				lambda_end_ = at;
				while (lambda_end_ < end && facts_.in_lambda(lambda_end_)) {
					++lambda_end_;
				}
			}
			const bool over_lines = lambda_end_ >= end;
			declare_parameters(at, end, over_lines ? statements_[statement_].block_end : statement_ + 1,
					over_lines ? NOT_FOUND : lambda_end_);
		}
	}

	/// Adds a use of the variable `found`, which the token at `at` names. `handed` says that the caller holds what it
	/// changes.
	void add_use(const Found &found, std::uint32_t at, Access access, bool handed = false) {
		const bool local = found.local != nullptr;
		out_.uses_.push_back(StaticRead::Use{ found.key, token(at).line, function_, access, local,
				handed || (!local && !token(at).text.starts_with('_')) });
	}

	/// Adds a write, which other scripts may read, of the name at `at` that is not a variable of this class.
	void add_outside_write(std::uint32_t at) {
		out_.uses_.push_back(StaticRead::Use{
				OUTSIDE_KEY | pair_key(owner_, ids_[at]), token(at).line, function_, Access::WRITE, false, true });
	}

	void read_mention(std::uint32_t at, std::uint32_t first, std::uint32_t end, bool declared,
			const Assignment &assignment) {
		if (!declared && is_at(at + 1, end, "=") && at + 1 != assignment.op) {
			return; // A key of a dictionary: `{ ant = 1 }`.
		}
		const Found found = find(at, first);
		if (found.variable == nullptr) {
			// A name that is no class, constant or value known here is the engine's or the script's that this one
			// extends. What another class has is read by its property.
			const std::string_view text = token(at).text;
			const bool named = is_before(at, 1, first, "as") || is_before(at, 1, first, "is") ||
					(in_lambda_ && (is_before(at, 1, first, ":") || is_before(at, 1, first, "->")));
			const bool known = is_one_of(NO_VARIABLES, text) || is_one_of(NUMBER_NAMES, text) || is_value_type(text) ||
					is_one_of(NUMBER_TYPES, text) || enums_.contains(text) || classes_.contains(text) ||
					engine_class(text).has_value();
			if (!named && !known && !(starts_with_capital(text) && is_at(at + 1, end, "."))) {
				add_event(Event::ACCESS, token(at).line);
			}
			return;
		}
		if (found.variable->constant) {
			return;
		}
		if (found.variable->accessor) {
			add_unread(at, first);
		}
		count_proven(Event::UNTYPED_USE, Mark::UNTYPED_IN_LOOP, when(Condition::UNTYPED, found.variable->untyped),
				token(at).line);
		if (found.local != nullptr && found.local->kind == LocalKind::LOOP) {
			return;
		}
		// A property of a value (`rect.size`) is a part of its variable.
		const bool target = at == assignment.base &&
				(!assignment.foreign || variable_type(*found.variable).is_object_of(TypeKind::VALUE));
		const bool calls = is_at(at + 1, end, ".") && is_name(at + 2, end) && is_at(at + 3, end, "(");
		// An engine's method of such a name changes no container.
		const bool changes = calls && !variable_type(*found.variable).is_object_of(TypeKind::ENGINE) &&
				(is_one_of(GROWING_METHODS, token(at + 2).text) || is_one_of(CHANGING_METHODS, token(at + 2).text));
		if (declared || target || changes) {
			const bool handed = found.local != nullptr && found.local->kind == LocalKind::PARAMETER &&
					(changes || is_at(at + 1, end, "["));
			add_use(found, at, Access::WRITE, handed);
		} else if (calls && is_one_of(PAINTING_CALLS, token(at + 2).text)) {
			add_use(found, at, Access::PAINT);
		}
		if (!declared && !changes && !(target && token(assignment.op).is("="))) {
			add_use(found, at, Access::READ);
		}
	}

	/// Counts a read or a write of the property at `at` of another object, the engine's or what may be. A constant of the
	/// engine, an enumeration's, a part of a value and a variable that an inner class of this script declares are none;
	/// one of those that runs code of its own is an unread call.
	void read_property(std::uint32_t at, std::uint32_t first, const Assignment &assignment) {
		if (at == assignment.property) {
			return; // `read_assignment` counts it.
		}
		const std::string_view text = token(at).text;
		const Type on = receiver_type(at, first);
		if (on.is_value() ||
				(starts_with_capital(text) &&
						(on.is_object_of(TypeKind::ENGINE) || enums_.contains(text) ||
								(is_name(at - 2, at) && enums_.contains(token(at - 2).text))))) {
			return;
		}
		if (on.is_object_of(TypeKind::SCRIPT) && on.owner != 0) {
			if (const Variable *member = member_in(on.owner, ids_[at]).first; member != nullptr) {
				if (member->accessor) {
					add_unread(at, first);
				}
				return;
			}
		}
		add_event(Event::ACCESS, token(at).line);
	}

	static bool is_node(const Type &on) {
		return on.is_object_of(TypeKind::ENGINE) && engine_class_has(on.engine, "add_child");
	}

	/// Counts a write to the node of the type `on` that the tokens `node` name, once a loop (`Mark::NODE_PER_ELEMENT`).
	/// `place` is the place or the look that it is given, empty where it is moved from where it was.
	void read_node_write(const Type &on, Range node, Range place, std::uint32_t line) {
		const Conditions proven = when(Condition::OF_ENGINE) | when(Condition::OF_NODE, is_node(on)) |
				when(Condition::BY_ELEMENT, !open_loops_.empty() && is_element(node));
		if (!is_proven(Mark::NODE_PER_ELEMENT, proven | runs())) {
			return;
		}
		OpenLoop &loop = open_loops_.back();
		if (!loop.writes_node) {
			loop.writes_node = true;
			loop.proven = proven | runs();
			add_event(Event::NODE_WRITE, line);
			loop.placed = static_cast<std::uint32_t>(out_.events_.size());
			add_event(Event::NONE, line);
		}
		loop.places_by_time = loop.places_by_time && rests_on_time(place, loop.timed);
	}

	/// Counts a write of a `MultiMesh`'s instances, whose values are the tokens `value`.
	void read_instance_write(Event event, bool by_element, Range value, std::uint32_t line) {
		const Conditions proven = when(Condition::OF_ENGINE) | when(Condition::BY_ELEMENT, by_element);
		std::vector<std::uint32_t> timed;
		if (count_proven(event, Mark::INSTANCE_WRITES, proven, line) && rests_on_time(value, timed) && !timed.empty()) {
			pending_places_.push_back(PendingPlace{
					static_cast<std::uint32_t>(out_.events_.size()), proven | runs(), std::move(timed) });
			add_event(Event::NONE, line);
		}
	}

	/// Counts an assignment to the member at `name`, on an object of the type `on`, as a call into the engine where that
	/// has `setter`, or as what may be one; true for the first.
	bool add_engine_write(std::uint32_t name, const Type &on, std::string_view setter) {
		if (on.is_value()) {
			return false;
		}
		const bool has_it = on.is_object_of(TypeKind::ENGINE) && engine_class_has(on.engine, setter);
		if (has_it) {
			add_engine_call(token(name).line);
		} else {
			add_event(Event::NAMED_WRITE, token(name).line);
		}
		return has_it;
	}

	/// Counts an assignment's write to a node, to a `MultiMesh`'s buffer or to what this script does not declare; true
	/// for the second.
	bool read_assignment(std::uint32_t first, std::uint32_t end, const Assignment &assignment) {
		const std::uint32_t op = assignment.op;
		const std::uint32_t line = token(op).line;
		const Range value{ op + 1, end };
		const bool sets = token(op).is("=");
		if (assignment.property != NOT_FOUND) {
			const std::uint32_t name = assignment.property;
			const Type on = receiver_type(name, first);
			const std::uint32_t start = name >= first + 2 ? chain_start(name - 2, first) : NOT_FOUND;
			if (add_engine_write(name, on, std::string(SETTER) + std::string(token(name).text)) && start != NOT_FOUND) {
				read_node_write(on, Range{ start, name - 1 }, sets ? value : Range{}, line);
			}
		}
		if (assignment.member != NOT_FOUND) {
			const Type on = receiver_type(assignment.member, first);
			if (!on.is_object_of(TypeKind::ENGINE) ||
					!engine_result(on.engine, token(assignment.member).text).has_value()) {
				// Whoever else holds the object may read it.
				add_outside_write(assignment.member);
			}
		} else if (assignment.base != NOT_FOUND && find(assignment.base, first).variable == nullptr) {
			add_outside_write(assignment.base);
		}
		if (is_before(op, 1, first, "buffer") && is_before(op, 2, first, ".") &&
				is_multimesh(receiver_type(op - 1, first))) {
			add_engine_call(line);
			read_instance_write(Event::INSTANCE_BUFFER, true, sets ? value : Range{}, line);
			return true;
		}
		return false;
	}

	static bool is_multimesh(const Type &on) {
		return on.is_object_of(TypeKind::ENGINE) && engine_class("MultiMesh") == on.engine;
	}

	/// Whether nothing gives a type to the array or the dictionary that is made at `at`, up to its bracket's end at
	/// `close` (`Condition::PLAIN`).
	bool stays_plain(std::uint32_t at, std::uint32_t close, std::uint32_t first, std::uint32_t end,
			const Assignment &assignment) const {
		if (is_keyword(head_of(statements_[statement_]), end, "const") || close == NOT_FOUND) {
			return false; // It is made once.
		}
		const std::uint32_t open = inside_[at];
		if (open == NOT_FOUND || open < first) {
			return close + 1 == end && at > first && is_given_plain(at, first, assignment);
		}
		if (!token(open).is("(")) {
			// In another literal, not an index.
			return open == first || !ends_operand(token(open - 1)) || token(open).is("{");
		}
		const bool whole = (at == open + 1 || token(at - 1).is(",")) &&
				matches_[open] != NOT_FOUND && (token(close + 1).is(",") || matches_[open] == close + 1);
		if (!whole || open == first || !is_name(open - 1, open)) {
			return false;
		}
		const std::string_view name = token(open - 1).text;
		if (is_before(open - 1, 1, first, ".")) {
			return receiver_type(open - 1, first).is_value() && is_value_method(name);
		}
		return own_callee(open - 1, first).function == NOT_FOUND &&
				(is_value_type(name) || is_maths_function(name) || is_general_function(name));
	}

	/// Whether what the token before `at` gives the value there to has no type for it: a variable with no element type,
	/// an element of one, or the result of a function that gives no typed one.
	bool is_given_plain(std::uint32_t at, std::uint32_t first, const Assignment &assignment) const {
		if (is_keyword(at - 1, at, "return")) {
			return !in_lambda_ && gives_plain_[function_];
		}
		const std::uint32_t head = head_of(statements_[statement_]);
		if (is_keyword(head, at, "var") && is_name(head + 1, at)) {
			const Found declared = find(head + 1, head);
			return (token(at - 1).is("=") || token(at - 1).is(":=")) && declared.variable != nullptr &&
					(declared.variable->untyped || declared.variable->container);
		}
		if (assignment.op + 1 != at || assignment.base == NOT_FOUND || !token(assignment.op).is("=")) {
			return false;
		}
		const Found found = find(assignment.base, first);
		if (found.variable == nullptr) {
			return false;
		}
		const std::uint32_t past = assignment.base + 1;
		if (past == assignment.op) {
			return found.variable->untyped || found.variable->container;
		}
		return found.variable->container && token(past).is("[") && matches_[past] == assignment.op - 1;
	}

	/// The type of what is beside the operator at `at`: `left` of it, or right.
	Type operand_type(std::uint32_t at, std::uint32_t first, std::uint32_t end, bool left) const {
		if (left) {
			const std::uint32_t start = at > first ? chain_start(at - 1, first) : NOT_FOUND;
			if (start == NOT_FOUND) {
				return Type{};
			}
			const bool product = start > first && is_one_of(NUMBER_OPERATORS, token(start - 1).text);
			return product ? A_NUMBER : chain_type(start, at, 0);
		}
		const std::uint32_t start = at + 1;
		if (is_at(start, end, "-")) {
			return A_NUMBER;
		}
		const std::uint32_t past = chain_end(start, end);
		if (past == start) {
			return Type{};
		}
		return past < end && is_one_of(NUMBER_OPERATORS, token(past).text) ? A_NUMBER : chain_type(start, past, 0);
	}

	/// The place past the chain of members, calls and indices that starts at `first`, or `first` where it is longer than
	/// is followed.
	std::uint32_t chain_end(std::uint32_t first, std::uint32_t end) const {
		if (first >= end || (token(first).kind == TokenKind::KEYWORD) ||
				(token(first).kind == TokenKind::OPERATOR && !opens_bracket(token(first)))) {
			return first;
		}
		std::uint32_t at = opens_bracket(token(first)) ? past_brackets(first, end) : first + 1;
		for (std::size_t link = 0; link < MOST_LINKS; ++link) {
			if (is_at(at, end, "(") || is_at(at, end, "[")) {
				at = past_brackets(at, end);
			} else if (is_at(at, end, ".") && is_name(at + 1, end)) {
				at += 2;
			} else {
				return at;
			}
		}
		return first;
	}

	/// Counts the operator at `at` between two operands: `text` where one of them is a text, arithmetic where they are
	/// known for no texts and no lists, else an operation that may be either.
	void add_operator(std::uint32_t at, std::uint32_t first, std::uint32_t end, bool text) {
		const Token &here = token(at);
		if (count_proven(Event::STRING, Mark::STRING_BUILDING, when(Condition::TEXT, text), here.line)) {
			return;
		}
		const bool sum = here.is("+") || here.is("+=");
		const bool percent = here.is("%") || here.is("%=");
		const bool numbers = !text &&
				(!(sum || percent) || operand_type(at, first, end, true).is_number() ||
						(sum && operand_type(at, first, end, false).is_number()));
		if (!count_proven(Event::ARITHMETIC, Mark::ARITHMETIC_SHARE, when(Condition::NUMBERS, numbers), here.line)) {
			add_operation(Event::OPERATOR, here.line);
		}
	}

	void read_operator(std::uint32_t at, std::uint32_t first, std::uint32_t end, const Assignment &assignment) {
		const Token &here = token(at);
		const bool after_operand = at > first && ends_operand(token(at - 1));
		const bool before_text = at + 1 < end && token(at + 1).kind == TokenKind::STRING;
		if (here.is("[") || here.is("{")) {
			if (!after_operand && !is_arm_) {
				count_proven(Event::CONTAINER, Mark::VARIANT_CONTAINERS,
						when(Condition::PLAIN, stays_plain(at, matches_[at], first, end, assignment)), here.line);
			}
		} else if (at == assignment.op) {
			if (here.is("=")) {
				return;
			}
			bool text = here.is("+=") && before_text;
			if (here.is("+=") && !text && at == assignment.base + 1) {
				const Found found = find(assignment.base, first);
				text = found.variable != nullptr && found.variable->string;
			}
			add_operator(at, first, end, text);
		} else if (after_operand && is_one_of(ARITHMETIC_OPERATORS, here.text)) {
			const bool after_text = token(at - 1).kind == TokenKind::STRING;
			add_operator(at, first, end,
					(here.is("%") && after_text) || (here.is("+") && (after_text || before_text)));
		}
	}

	/// What a call of the name numbered `id`, which is `name`, runs on an object of the script's class at `owner`: the
	/// first that has it of that class and those it extends.
	Callee callee_in(std::uint32_t owner, std::uint32_t id, std::string_view name) const {
		for (std::size_t link = 0; link < MOST_LINKS; ++link) {
			const auto function = by_owner_.find(pair_key(owner, id));
			if (function != by_owner_.end()) {
				return Callee{ function->second, false, true };
			}
			const Type &base = bases_[owner];
			if (base.is_object_of(TypeKind::ENGINE)) {
				return Callee{ NOT_FOUND, engine_class_has(base.engine, name), true };
			}
			if (!base.is_object_of(TypeKind::SCRIPT) || base.owner == 0) {
				break;
			}
			owner = base.owner;
		}
		return Callee{};
	}

	/// What the call at `at`, made on the script itself, runs. An inner class sees the functions of the script too.
	Callee own_callee(std::uint32_t at, std::uint32_t first) const {
		const Callee callee = callee_in(owner_, ids_[at], token(at).text);
		if (callee.function != NOT_FOUND || callee.engine || owner_ == 0 || is_before(at, 1, first, ".")) {
			return callee;
		}
		const auto outer = by_owner_.find(pair_key(0, ids_[at]));
		return outer != by_owner_.end() ? Callee{ outer->second, false, true } : callee;
	}

	/// What the call at `at` runs on an object of the type `on`.
	Callee callee_on(const Type &on, std::uint32_t at) const {
		if (on.is_object_of(TypeKind::ENGINE)) {
			return Callee{ NOT_FOUND, engine_class_has(on.engine, token(at).text), true };
		}
		if (on.is_object_of(TypeKind::SCRIPT) && on.owner != 0) {
			return callee_in(on.owner, ids_[at], token(at).text);
		}
		return Callee{};
	}

	/// What the call at `at` runs, as far as the script shows the class it is made on.
	Callee callee_of(std::uint32_t at, std::uint32_t first) const {
		if (!is_before(at, 1, first, ".") || is_own(at, first)) {
			return own_callee(at, first);
		}
		return callee_on(is_before(at, 2, first, "super") ? bases_[owner_] : receiver_type(at, first), at);
	}

	void add_call(std::uint32_t callee, std::uint32_t line) {
		out_.calls_.push_back(StaticRead::Call{ line, callee, !open_loops_.empty() });
	}

	/// Counts a call of code that this script may not show, whose name is at `at`: an `UNREAD_CALL`, or a `NAMED_CALL`
	/// where the engine has a method of its name.
	void add_unread(std::uint32_t at, std::uint32_t first, Event event = Event::UNREAD_CALL) {
		const bool named = is_before(at, 1, first, ".") && at >= first + 2 && is_name(at - 2, at);
		std::string name = named ? std::string(token(at - 2).text) + "." : std::string();
		name += token(at).text;
		out_.unread_.push_back(UnreadCall{ std::move(name), token(at).line });
		add_event(event, token(at).line);
	}

	/// Counts the call whose name is at `at`; true where it writes a `MultiMesh`'s instances.
	bool read_call(std::uint32_t at, std::uint32_t first, std::uint32_t end, const Assignment &assignment) {
		const std::string_view name = token(at).text;
		const std::uint32_t line = token(at).line;
		const bool member = is_before(at, 1, first, ".");
		const bool own = !member || is_own(at, first);
		if (name == "super") {
			add_unread(at, first);
			return false;
		}
		Type on;
		if (!own) {
			on = is_before(at, 2, first, "super") ? bases_[owner_] : receiver_type(at, first);
		}
		const Callee callee = own ? own_callee(at, first) : callee_on(on, at);
		if (callee.function != NOT_FOUND) {
			if (in_lambda_) {
				// What runs the lambda is not read, so neither is what it runs.
				add_unread(at, first);
				return false;
			}
			add_call(callee.function, line);
			add_event(Event::OTHER_CALL, line);
			return false;
		}
		if (is_one_of(DISPATCHES, name)) {
			if (gives_result(at, end)) {
				add_event(Event::EMIT, line);
			}
			add_unread(at, first);
			return false;
		}
		if (member && name == "new") {
			read_new(on, at, first);
			return false;
		}
		if (on.is_value()) {
			read_value_call(on, at, first, end);
			return false;
		}
		if (!member && read_global_call(at, first, end, assignment)) {
			return false;
		}
		if (!callee.engine) {
			// On an object of no known class, or of a class that this script does not show, a name says nothing.
			add_unread(at, first, is_engine_method(name) ? Event::NAMED_CALL : Event::UNREAD_CALL);
			return false;
		}
		add_engine_call(line);
		const std::vector<Range> arguments = matches_[at + 1] != NOT_FOUND ? arguments_of(at + 1, end) : std::vector<Range>();
		if (!own && places_node(name)) {
			if (const std::uint32_t start = chain_start(at - 2, first); start != NOT_FOUND) {
				const bool sets = name.starts_with(SETTER) && arguments.size() == 1;
				read_node_write(on, Range{ start, at - 1 }, sets ? arguments[0] : Range{}, line);
			}
		}
		if (is_one_of(LOOKUPS, name)) {
			count_proven(Event::NODE_LOOKUP, Mark::NODE_LOOKUPS, when(Condition::OF_ENGINE), line);
		} else if (is_one_of(PIXEL_CALLS, name)) {
			// The place of the pixel: one argument, or two.
			const std::size_t places = name.ends_with("v") ? 1U : 2U;
			const bool by_pixel = arguments.size() >= places &&
					names_loop(Range{ arguments[0].first, arguments[places - 1].end }, true);
			count_proven(Event::PIXEL, Mark::PIXEL_LOOP, when(Condition::OF_ENGINE) | when(Condition::BY_ELEMENT, by_pixel),
					line);
		} else if (name == "duplicate" || name == "instantiate") {
			count_proven(Event::ALLOCATION, Mark::ALLOCATIONS_IN_LOOP, when(Condition::MAKES_OBJECT), line);
		} else if (is_one_of(INSTANCE_SETTERS, name)) {
			// The server's first argument is the `MultiMesh`.
			const std::size_t index = name.starts_with(SERVER_PREFIX) ? 1U : 0U;
			const bool given = arguments.size() == index + 2;
			read_instance_write(Event::INSTANCE, given && names_loop(arguments[index], false),
					given ? Range{ arguments[index].first, arguments[index + 1].end } : Range{}, line);
			return true;
		} else if (is_one_of(INSTANCE_BUFFERS, name) && (name.starts_with(SERVER_PREFIX) || is_multimesh(on))) {
			read_instance_write(Event::INSTANCE_BUFFER, true,
					arguments.empty() ? Range{} : arguments[name.starts_with(SERVER_PREFIX) ? arguments.size() - 1 : 0U],
					line);
			return true;
		}
		return false;
	}

	/// Whether the call at `at` is an `emit` or an `emit_signal` that gives the signal a value.
	bool gives_result(std::uint32_t at, std::uint32_t end) const {
		if (token(at).is("emit")) {
			return !is_at(at + 2, end, ")");
		}
		if (!token(at).is("emit_signal")) {
			return false;
		}
		const std::uint32_t past = past_brackets(at + 1, end);
		for (std::uint32_t inner = at + 2; inner < past; ++inner) {
			if (token(inner).is(",") && inside_[inner] == at + 1) {
				return true;
			}
		}
		return false;
	}

	/// Counts the `new` at `at` of the class `on`: it runs the `_init` of a script's class.
	void read_new(const Type &on, std::uint32_t at, std::uint32_t first) {
		const std::uint32_t line = token(at).line;
		const bool inner = on.is_object_of(TypeKind::SCRIPT) && on.owner != 0;
		const Found made_of = is_mention(at - 2, first, at) ? find(at - 2, first) : Found();
		count_proven(Event::ALLOCATION, Mark::ALLOCATIONS_IN_LOOP,
				when(Condition::MAKES_OBJECT,
						inner || on.is_object_of(TypeKind::ENGINE) ||
								(made_of.variable != nullptr && made_of.variable->preloaded)),
				line);
		const Callee made = inner ? callee_in(on.owner, init_id_, "_init") : Callee{};
		if (made.function != NOT_FOUND && !in_lambda_) {
			add_call(made.function, line);
		}
		if ((made.known && !in_lambda_) || on.is_object_of(TypeKind::ENGINE)) {
			add_operation(Event::OTHER_CALL, line);
		} else {
			add_unread(at, first);
		}
	}

	/// Counts the call at `at` of a global function or a constructor; false for any other.
	bool read_global_call(
			std::uint32_t at, std::uint32_t first, std::uint32_t end, const Assignment &assignment) {
		const std::string_view name = token(at).text;
		const std::uint32_t line = token(at).line;
		if (is_maths_function(name)) {
			count_proven(Event::ARITHMETIC, Mark::ARITHMETIC_SHARE, when(Condition::NUMBERS), line);
			return true;
		}
		if (!is_value_type(name) && !is_one_of(NUMBER_TYPES, name) && !is_general_function(name)) {
			return false;
		}
		add_operation(Event::OTHER_CALL, line);
		if (name == "str") {
			count_proven(Event::STRING, Mark::STRING_BUILDING, when(Condition::TEXT), line);
		} else if (name == "Array" || name == "Dictionary") {
			count_proven(Event::CONTAINER, Mark::VARIANT_CONTAINERS,
					when(Condition::PLAIN, stays_plain(at, matches_[at + 1], first, end, assignment)),
					line);
		}
		return true;
	}

	/// Counts a call of the method at `at` on a built-in value. One that runs a callable for each element is an unread
	/// call.
	void read_value_call(const Type &on, std::uint32_t at, std::uint32_t first, std::uint32_t end) {
		const std::string_view name = token(at).text;
		const std::uint32_t line = token(at).line;
		if (is_one_of(ELEMENT_DISPATCHES, name)) {
			add_unread(at, first);
			return;
		}
		add_operation(Event::OTHER_CALL, line);
		if (on.elements && !is_one_of(SINGLE_METHODS, name)) {
			add_event(Event::LOOP, line);
		}
		if (!is_value_method(name)) {
			// `connect` and its like: a signal's or a callable's own object is the engine's.
			add_event(Event::ACCESS, line);
		} else if (is_one_of(TEXT_METHODS, name)) {
			count_proven(Event::STRING, Mark::STRING_BUILDING, when(Condition::TEXT), line);
		} else if (is_one_of(GROWING_METHODS, name) && is_mention(at - 2, first, end)) {
			const Found found = find(at - 2, first);
			count_proven(Event::CONTAINER, Mark::VARIANT_CONTAINERS,
					when(Condition::PLAIN, found.variable != nullptr && found.variable->container), line);
		}
	}

	/// Whether a method of this name moves, turns or shows the node it is called on.
	static bool places_node(std::string_view name) {
		return is_one_of(STEPPING_METHODS, name) || is_one_of(PLACING_METHODS, name) ||
				(name.starts_with(SETTER) && is_one_of(TRANSFORM_PROPERTIES, name.substr(SETTER.size())));
	}

	/// Reads a call on `GubbinsScope`: its method is at `method`, and `past` is just past its brackets.
	void read_scope_call(const Statement &statement, std::uint32_t method, std::uint32_t past) {
		const Token &called = token(method);
		if (called.is("end") || called.is("end_with")) {
			end_scope(method, statement.indent, called.is("end_with"));
			return;
		}
		if (called.is("elements")) {
			note_scopes(statement.indent, &ScopeSite::notes_elements);
			return;
		}
		if (!called.is("begin") && !called.is("begin_for")) {
			return;
		}
		const std::uint32_t first = method + 2;
		const std::uint32_t end = token(past - 1).is(")") ? past - 1 : past;
		std::uint32_t comma = first;
		std::uint32_t depth = 0;
		while (comma < end && !(depth == 0 && token(comma).is(","))) {
			if (opens_bracket(token(comma))) {
				++depth;
			} else if (closes_bracket(token(comma))) {
				depth -= depth > 0 ? 1U : 0U;
			}
			++comma;
		}
		ScopeSite site;
		site.name_text = source_of(first, comma);
		if (called.is("begin_for")) {
			site.subject = source_of(comma + 1, end);
		}
		site.lines = LineRange{ called.line, called.line };
		site.function = function_;
		site.in_loop = !open_loops_.empty();
		if (first + 1 == comma) {
			if (token(first).kind == TokenKind::STRING) {
				site.name = string_content(token(first));
			} else if (is_name(first, comma)) {
				const Found found = find(first, first);
				if (found.variable != nullptr && found.variable->constant) {
					site.name = found.variable->text;
				}
			}
		}
		open_scopes_.push_back(
				OpenScope{ static_cast<std::uint32_t>(out_.scopes_.size()), statement.indent, 0, NOT_FOUND });
		out_.scopes_.push_back(std::move(site));
	}

	/// Notes on the innermost open scope that a statement so deep gives it something, and with it on each other deeper
	/// one, since those are alternatives.
	void note_scopes(std::uint32_t indent, bool ScopeSite::*note) {
		bool innermost = true;
		for (auto open = open_scopes_.rbegin(); open != open_scopes_.rend() && (innermost || open->indent > indent);
				++open, innermost = false) {
			out_.scopes_[open->site].*note = true;
		}
	}

	/// The end whose method is at `method` closes the innermost open scope where that is no less deep, and with a deeper
	/// one every other deeper one, since those are alternatives. Past a scope that is less deep, it is an early exit.
	void end_scope(std::uint32_t method, std::uint32_t indent, bool with_result) {
		if (open_scopes_.empty()) {
			return;
		}
		if (with_result) {
			note_scopes(indent, &ScopeSite::notes_result);
		}
		const std::uint32_t line = token(method).line;
		if (open_scopes_.back().indent < indent) {
			open_scopes_.back().early_end = line;
			open_scopes_.back().early = method;
			return;
		}
		const bool deeper = open_scopes_.back().indent > indent;
		do {
			ScopeSite &site = out_.scopes_[open_scopes_.back().site];
			site.lines.last = line;
			site.closed = true;
			site.end = method;
			open_scopes_.pop_back();
		} while (deeper && !open_scopes_.empty() && open_scopes_.back().indent > indent);
	}

	// The whole script.

	/// Adds the reads of the script's variables outside its functions: in a property's `set` or `get`, in the value of a
	/// member (a lambda there runs later), and in a text that is a variable's name.
	void read_uses_elsewhere() {
		function_ = NO_FUNCTION;
		for (const FunctionPlace &member : member_statements_) {
			owner_ = member.owner;
			const Statement &statement = statements_[member.statement];
			const std::uint32_t end = statements_[statement.block_end - 1].end;
			for (std::uint32_t at = statement.first; at < end; ++at) {
				if (is_mention(at, statement.first, end) && !is_before(at, 1, statement.first, "var") &&
						!is_before(at, 1, statement.first, "const")) {
					const Found found = find(at, statement.first);
					if (found.variable != nullptr && !found.variable->constant) {
						add_read_elsewhere(found.key, token(at).line);
					}
				}
			}
		}
		for (const auto &[key, variable] : members_) {
			if (!variable.constant && facts_.is_in_text(static_cast<std::uint32_t>(key & 0xFFFFFFFFU))) {
				add_read_elsewhere(key, 0);
			}
		}
	}

	void add_read_elsewhere(std::uint64_t key, std::uint32_t line) {
		out_.uses_.push_back(StaticRead::Use{ key, line, NOT_FOUND, Access::READ, false, false });
	}

	/// Takes back each loop over the list of a loop around it where a call in that one may give the variable another.
	void settle_nested_loops() {
		const auto on_lines = [](const auto &calls, LineRange lines) {
			const auto at = std::lower_bound(calls.begin(), calls.end(), lines.first,
					[](const auto &call, std::uint32_t line) { return call.line < line; });
			return at != calls.end() && at->line <= lines.last;
		};
		for (const PendingLoop &loop : pending_loops_) {
			if (on_lines(out_.calls_, loop.lines) || on_lines(out_.unread_, loop.lines)) {
				out_.events_[loop.event].event = Event::NONE;
			}
		}
	}

	/// Counts each write of a place whose variables are all functions of the time (`Condition::FROM_TIME`).
	void settle_time_places() {
		for (const PendingPlace &place : pending_places_) {
			const bool from_time = std::all_of(
					place.timed.begin(), place.timed.end(), [this](std::uint32_t id) { return timed_.contains(id); });
			if (is_proven(Mark::TIME_PLACED, place.proven | when(Condition::FROM_TIME, from_time))) {
				out_.events_[place.event].event = Event::TIME_PLACE;
			}
		}
	}

	/// Finds the functions that may call themselves: those left once each that calls none left, then each that none left
	/// calls, is taken away. One between two of them is left too.
	void find_recursion() {
		const std::size_t count = out_.functions_.size();
		std::vector<std::vector<std::uint32_t>> callees(count);
		std::vector<std::vector<std::uint32_t>> callers(count);
		for (const StaticRead::Call &call : out_.calls_) {
			const std::uint32_t caller = out_.function_at(call.line);
			if (caller != NOT_FOUND) {
				callees[caller].push_back(call.callee);
				callers[call.callee].push_back(caller);
			}
		}
		out_.recursive_.assign(count, true);
		const auto peel = [this, count](const auto &needs, const auto &frees) {
			std::vector<std::size_t> left(count, 0);
			std::vector<std::uint32_t> free;
			for (std::uint32_t index = 0; index < count; ++index) {
				left[index] = static_cast<std::size_t>(std::count_if(needs[index].begin(), needs[index].end(),
						[this](std::uint32_t other) { return out_.recursive_[other]; }));
				if (left[index] == 0 && out_.recursive_[index]) {
					free.push_back(index);
				}
			}
			while (!free.empty()) {
				const std::uint32_t index = free.back();
				free.pop_back();
				out_.recursive_[index] = false;
				for (const std::uint32_t other : frees[index]) {
					if (--left[other] == 0 && out_.recursive_[other]) {
						free.push_back(other);
					}
				}
			}
		};
		peel(callees, callers);
		peel(callers, callees);
	}

	void find_per_frame() {
		reach_from_roots(true, &ScriptFunction::in_physics_step);
		reach_from_roots(false, &ScriptFunction::in_process_step);
		for (ScriptFunction &function : out_.functions_) {
			function.per_frame = function.in_physics_step || function.in_process_step;
		}
	}

	/// Sets `runs` on each root of the physics step (or, not `physics`, on each other root) and on all that it calls.
	void reach_from_roots(bool physics, bool ScriptFunction::*runs) {
		StaticRead::Path path = out_.path_alone(LineRange{});
		for (ScriptFunction &function : out_.functions_) {
			if (function.per_frame_root && (function.name == PHYSICS_ROOT) == physics) {
				function.*runs = true;
				out_.follow(function.lines, path);
			}
		}
		for (std::size_t index = 0; index < path.reached.size(); ++index) {
			if (path.reached[index] != StaticRead::Reached::NO) {
				out_.functions_[index].*runs = true;
			}
		}
	}

	const ScriptText &text_;
	const std::vector<Token> &tokens_;
	const std::vector<Statement> &statements_;
	StaticRead &out_;

	/// Each token's name number, `NOT_FOUND` for one that is not a name, and each name by its number.
	std::vector<std::uint32_t> ids_;
	std::vector<std::string_view> names_;
	/// Each bracket's other one, `NOT_FOUND` for a token that is not one or has none.
	std::vector<std::uint32_t> matches_;
	/// The innermost bracket open at each token, `NOT_FOUND` for none.
	std::vector<std::uint32_t> inside_;
	/// The owner number of each inner class, by its name.
	std::unordered_map<std::string_view, std::uint32_t> classes_;
	/// The name number of `_init`, where a class of the script has one.
	std::uint32_t init_id_ = NOT_FOUND;
	/// The members and constants, by class and name.
	std::unordered_map<std::uint64_t, Variable> members_;
	/// Every member's name, whatever its class.
	std::unordered_set<std::uint32_t> member_names_;
	/// The enumerations' names, and the constants of those with none.
	std::unordered_set<std::string_view> enums_;
	/// Each function, and each member's declaration, with its class.
	std::vector<FunctionPlace> bodies_;
	std::vector<FunctionPlace> member_statements_;
	/// What each function gives, by its place, and whether that is any container or any value; and what each class
	/// extends, by its owner number.
	std::vector<Type> returns_;
	std::vector<bool> gives_plain_;
	std::vector<Type> bases_;
	std::vector<InferredMember> inferred_;
	std::unordered_map<std::uint64_t, std::uint32_t> by_owner_;
	/// What is done with each name anywhere in the script.
	ScriptFacts facts_;
	/// What waits for the whole script to be read, and the names of the variables that are functions of the time.
	std::vector<PendingLoop> pending_loops_;
	std::vector<PendingPlace> pending_places_;
	std::unordered_set<std::uint32_t> timed_;

	// The function being read.
	std::uint32_t function_ = 0;
	std::uint32_t owner_ = 0;
	bool draws_ = false;
	/// The statement being read.
	std::uint32_t statement_ = 0;
	/// Whether the token being read is in a lambda, and the token past the outermost lambda that was read last.
	bool in_lambda_ = false;
	std::uint32_t lambda_end_ = 0;
	/// Whether the statement being read is an arm of a `match`, whose brackets are patterns.
	bool is_arm_ = false;
	/// By name number.
	std::vector<Local> locals_;
	std::vector<Hidden> hidden_;
	std::vector<OpenLoop> open_loops_;
	std::vector<OpenScope> open_scopes_;
};

StaticRead StaticRead::of(std::string_view source) {
	StaticRead out;
	const ScriptText text = read_gdscript(source);
	out.complete_ = text.complete;
	StaticReader(text, out).read();
	return out;
}

std::size_t StaticRead::places_of(std::string_view name) const {
	std::unordered_set<std::uint32_t> ends;
	std::size_t unended = 0;
	for (const ScopeSite &scope : scopes_) {
		if (scope.name == name) {
			unended += scope.end == NOT_FOUND ? 1U : 0U;
			ends.insert(scope.end);
		}
	}
	ends.erase(NOT_FOUND);
	return ends.size() + unended;
}

std::uint32_t StaticRead::function_at(std::uint32_t line) const {
	const auto after = std::upper_bound(functions_.begin(), functions_.end(), line,
			[](std::uint32_t at, const ScriptFunction &function) { return at < function.lines.first; });
	if (after == functions_.begin()) {
		return NOT_FOUND;
	}
	const auto found = after - 1;
	return found->lines.contains(line) ? static_cast<std::uint32_t>(found - functions_.begin()) : NOT_FOUND;
}

bool StaticRead::Path::leaves_out(std::uint32_t line) const {
	const auto after = std::upper_bound(left_out.begin(), left_out.end(), line,
			[](std::uint32_t at, const LineRange &range) { return at < range.first; });
	return after != left_out.begin() && (after - 1)->contains(line);
}

bool StaticRead::Path::holds(std::uint32_t line, std::uint32_t function) const {
	return (lines.contains(line) || (function != NOT_FOUND && reached[function] != Reached::NO)) && !leaves_out(line);
}

StaticRead::Path StaticRead::path_alone(LineRange lines) const {
	Path path;
	path.lines = lines;
	path.reached.assign(functions_.size(), Reached::NO);
	return path;
}

StaticRead::Path StaticRead::path_from(LineRange lines) const {
	Path path = path_alone(lines);
	follow(lines, path);
	return path;
}

StaticRead::Path StaticRead::path_of_scope(std::size_t scope) const {
	const LineRange own = scopes_[scope].lines;
	const std::uint32_t own_end = scopes_[scope].end;
	Path path = path_alone(own);
	for (std::size_t index = 0; index < scopes_.size(); ++index) {
		const LineRange other = scopes_[index].lines;
		// One with the same end is another way to begin the same work, and one begun before it is around it. One elsewhere
		// matters where the path calls its function.
		const bool nested = index > scope && other.last <= own.last && scopes_[index].end != own_end;
		const bool elsewhere = other.last < own.first || other.first > own.last;
		if (index == scope || !scopes_[index].closed || (!nested && !elsewhere)) {
			continue;
		}
		if (!path.left_out.empty() && path.left_out.back().last >= other.first) {
			path.left_out.back().last = std::max(path.left_out.back().last, other.last);
		} else {
			path.left_out.push_back(other);
		}
	}
	follow(own, path);
	return path;
}

void StaticRead::follow(LineRange lines, Path &path) const {
	struct Run {
		LineRange lines;
		bool in_loop = false;
	};
	std::vector<Run> runs{ Run{ lines, false } };
	while (!runs.empty()) {
		const Run run = runs.back();
		runs.pop_back();
		auto call = std::lower_bound(calls_.begin(), calls_.end(), run.lines.first,
				[](const Call &at, std::uint32_t line) { return at.line < line; });
		for (; call != calls_.end() && call->line <= run.lines.last; ++call) {
			if (path.leaves_out(call->line)) {
				continue;
			}
			// Each function is queued at most twice: once run, then once in a loop.
			const Reached how = run.in_loop || call->in_loop ? Reached::IN_LOOP : Reached::ONCE;
			if (how > path.reached[call->callee]) {
				path.reached[call->callee] = how;
				runs.push_back(Run{ functions_[call->callee].lines, how == Reached::IN_LOOP });
			}
		}
	}
}

Marks StaticRead::marks(LineRange lines) const {
	return marks_of(path_from(lines));
}

Marks StaticRead::marks_of_lines(LineRange lines) const {
	return marks_of(path_alone(lines));
}

Marks StaticRead::marks_of_scope(std::size_t scope) const {
	return marks_of(path_of_scope(scope));
}

std::vector<UnreadCall> StaticRead::unread_calls(LineRange lines) const {
	return unread_on(path_from(lines));
}

std::vector<UnreadCall> StaticRead::unread_calls_of_scope(std::size_t scope) const {
	return unread_on(path_of_scope(scope));
}

std::vector<UnreadCall> StaticRead::unread_on(const Path &path) const {
	std::vector<UnreadCall> calls;
	for (const UnreadCall &call : unread_) {
		if (path.holds(call.line, function_at(call.line)) &&
				std::none_of(calls.begin(), calls.end(),
						[&call](const UnreadCall &other) { return other.name == call.name; })) {
			calls.push_back(call);
		}
	}
	return calls;
}

std::size_t StaticRead::results_shared(const Path &path) const {
	std::unordered_set<std::uint64_t> written;
	for (const Use &use : uses_) {
		if (use.shared && use.access != Access::READ && path.holds(use.line, use.function)) {
			written.insert(use.variable);
		}
	}
	return written.size();
}

std::size_t StaticRead::results_read(const Path &path) const {
	std::unordered_set<std::uint64_t> written;
	for (const Use &use : uses_) {
		if (use.access == Access::WRITE && path.holds(use.line, use.function)) {
			written.insert(use.variable);
		}
	}
	std::unordered_set<std::uint64_t> read;
	for (const Use &use : uses_) {
		// A local's later line in its function may be past the path, or in a scope inside it.
		if (use.access == Access::READ && !path.holds(use.line, use.function) &&
				(!use.local || use.line >= path.lines.first) && written.contains(use.variable)) {
			read.insert(use.variable);
		}
	}
	return read.size();
}

Marks StaticRead::marks_of(const Path &path) const {
	Tally tally{};
	const auto count = [this, &tally, &path](LineRange over, Reached how) {
		auto at = std::lower_bound(events_.begin(), events_.end(), over.first,
				[](const EventAt &one, std::uint32_t line) { return one.line < line; });
		for (; at != events_.end() && at->line <= over.last; ++at) {
			const Event event = at->event;
			// A called function's `return` gives its value to the hot path itself.
			if (path.leaves_out(at->line) ||
					(how != Reached::NO && (path.lines.contains(at->line) || event == Event::RETURN_VALUE))) {
				continue;
			}
			const std::size_t column = at->in_loop || how == Reached::IN_LOOP ? 1U : 0U;
			++tally[static_cast<std::size_t>(event)][column];
		}
	};
	count(path.lines, Reached::NO);
	for (std::size_t index = 0; index < path.reached.size(); ++index) {
		if (path.reached[index] != Reached::NO) {
			count(functions_[index].lines, path.reached[index]);
		}
	}

	const auto once = [&tally](Event event) { return tally[static_cast<std::size_t>(event)][0]; };
	const auto looped = [&tally](Event event) { return tally[static_cast<std::size_t>(event)][1]; };
	const auto all = [&once, &looped](Event event) { return once(event) + looped(event); };
	const auto operations = [](const auto &of) {
		return of(Event::ENGINE_CALL) + of(Event::NAMED_CALL) + of(Event::NAMED_WRITE) + of(Event::OTHER_CALL) +
				of(Event::UNREAD_CALL) + of(Event::OPERATOR) + of(Event::ARITHMETIC) + of(Event::BRANCH);
	};
	const std::uint32_t in_loops = operations(looped);
	const std::uint32_t whole = in_loops > 0 ? in_loops : operations(once);
	const auto share_of = [&once, &looped, in_loops, whole](Event event) {
		return share(in_loops > 0 ? looped(event) : once(event), whole);
	};

	std::uint32_t recursive = 0;
	for (std::size_t index = 0; index < path.reached.size(); ++index) {
		recursive += path.reached[index] != Reached::NO && recursive_[index] ? 1U : 0U;
	}
	// A function that calls itself is a loop that no line shows.
	const auto repeated = [&once, &looped, recursive](Event event) {
		return looped(event) + (recursive > 0 ? once(event) : 0U);
	};

	Marks marks;
	const auto set = [&marks](Mark mark, double value) { marks.values[static_cast<std::size_t>(mark)] = value; };
	set(Mark::UNTYPED_IN_LOOP, looped(Event::UNTYPED_USE));
	set(Mark::VARIANT_CONTAINERS, all(Event::CONTAINER));
	set(Mark::STRING_BUILDING, all(Event::STRING));
	set(Mark::ENGINE_CALLS_IN_LOOP, looped(Event::ENGINE_CALL));
	set(Mark::POSSIBLE_ENGINE_CALLS_IN_LOOP,
			repeated(Event::NAMED_CALL) + repeated(Event::NAMED_WRITE) + repeated(Event::ACCESS) +
					(recursive > 0 ? once(Event::ENGINE_CALL) : 0U));
	set(Mark::ENGINE_CALL_SHARE, share_of(Event::ENGINE_CALL));
	set(Mark::NODE_LOOKUPS, all(Event::NODE_LOOKUP));
	set(Mark::NESTED_SAME, all(Event::NESTED_SAME));
	set(Mark::TIME_STEPPED, all(Event::TIME_STEP));
	set(Mark::ARITHMETIC_SHARE, share_of(Event::ARITHMETIC));
	set(Mark::BRANCH_SHARE, share_of(Event::BRANCH));
	set(Mark::PIXEL_LOOP, looped(Event::PIXEL));
	set(Mark::INSTANCE_WRITES, looped(Event::INSTANCE) + all(Event::INSTANCE_BUFFER));
	set(Mark::CPU_READS_RESULT, static_cast<double>(results_read(path)) +
					static_cast<double>(all(Event::RETURN_VALUE) + all(Event::EMIT)));
	set(Mark::ALLOCATIONS_IN_LOOP, looped(Event::ALLOCATION));
	set(Mark::NODE_PER_ELEMENT, looped(Event::NODE_WRITE));
	set(Mark::UNREAD_CALLS, all(Event::UNREAD_CALL) + all(Event::NAMED_CALL));
	set(Mark::PUBLIC_RESULTS, static_cast<double>(results_shared(path)));
	set(Mark::LOOPS, all(Event::LOOP));
	set(Mark::RECURSIVE_FUNCTIONS, recursive);
	set(Mark::TIME_PLACED, all(Event::TIME_PLACE));
	return marks;
}

} // namespace gubbins::advisor
