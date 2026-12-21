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

namespace gubbins::advisor {

namespace {

/// Each mark's name, in the enum's order.
constexpr std::array<std::string_view, MARK_COUNT> MARK_NAMES{ "static.untyped_in_loop", "static.variant_containers",
	"static.string_building", "static.engine_calls_in_loop", "static.possible_engine_calls_in_loop",
	"static.engine_call_share", "static.node_lookups", "static.nested_same", "static.time_stepped",
	"static.arithmetic_share", "static.branch_share", "static.pixel_loop", "static.instance_writes",
	"static.cpu_reads_result", "static.allocations_in_loop", "static.node_per_element", "static.unread_calls",
	"static.public_results", "static.loops" };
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

/// The calls of a container that run a callable for its elements.
constexpr std::array<std::string_view, 9> ELEMENT_DISPATCHES{ "all", "any", "bsearch_custom", "filter", "find_custom",
	"map", "reduce", "rfind_custom", "sort_custom" };

/// The functions of a script that run before its frames do.
constexpr std::array<std::string_view, 3> SETUP_FUNCTIONS{ "_init", "_enter_tree", "_ready" };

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

constexpr std::string_view SCOPE_CLASS = "GubbinsScope";
constexpr std::string_view SETTER = "set_";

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

/// How many tokens are looked at to tell whether a step rests on the time alone; past them that is not known.
constexpr std::uint32_t MOST_STEP_TOKENS = 256;

/// How many unread calls `unread_text` names.
constexpr std::size_t MOST_NAMED = 8;

/// How many of the loops around a call are looked at for `Mark::NESTED_SAME`, so deep nesting costs no more.
constexpr std::size_t CALLER_LOOPS = 8;

template <std::size_t Count>
bool is_one_of(const std::array<std::string_view, Count> &names, std::string_view name) {
	return std::find(names.begin(), names.end(), name) != names.end();
}

/// Whether `name` is written as a class or a constant is.
bool starts_with_capital(std::string_view name) {
	return !name.empty() && name.front() >= 'A' && name.front() <= 'Z';
}

/// Two 32-bit places as one key.
constexpr std::uint64_t pair_key(std::uint32_t high, std::uint32_t low) {
	return (static_cast<std::uint64_t>(high) << 32U) | low;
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

	bool is_value() const { return elements || kind == TypeKind::VALUE; }
	bool is_object_of(TypeKind of) const { return !elements && kind == of; }
};

/// A built-in value that holds no elements; an array of values; and a container of elements of any type.
constexpr Type A_VALUE{ TypeKind::VALUE, 0, false, false, 0 };
constexpr Type VALUE_ARRAY{ TypeKind::VALUE, 0, true, false, 0 };
constexpr Type ANY_CONTAINER{ TypeKind::UNKNOWN, 0, true, false, 0 };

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
	/// Whether it is a member whose reads or writes run code of their own.
	bool accessor = false;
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
	/// The tokens it takes its value from, or those of what its loop runs over: `NOT_FOUND` for none.
	std::uint32_t value = NOT_FOUND;
	std::uint32_t value_end = NOT_FOUND;
};

/// The type of an element of `container`: by an index, or as a loop gives it where `looped`.
Type element_of(const Type &container, bool looped) {
	if (!container.elements) {
		// An index or a loop over any other value (a string, a vector, a number) gives a value.
		return container.kind == TypeKind::VALUE ? A_VALUE : Type{};
	}
	if (looped && container.keyed) {
		return Type{};
	}
	return Type{ container.kind, container.engine, false, false, container.owner };
}

/// The type that the word `name` stands for.
Type type_named(std::string_view name) {
	if (const std::optional<EngineClass> known = engine_class(name)) {
		return Type{ TypeKind::ENGINE, *known, false, false, 0 };
	}
	if (name == "Variant") {
		return Type{};
	}
	if (name == "Array" || name == "Dictionary") {
		return Type{ TypeKind::UNKNOWN, 0, true, name == "Dictionary", 0 };
	}
	if (is_value_type(name)) {
		return name.starts_with("Packed") ? VALUE_ARRAY : A_VALUE;
	}
	const bool value = is_one_of(NUMBER_TYPES, name) || is_one_of(NUMBER_NAMES, name) || name == "void";
	return value ? A_VALUE : Type{ TypeKind::SCRIPT, 0, false, false, 0 };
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
	return variable.string ? A_VALUE : Type{};
}

/// How often the function being read assigns to one name.
struct Assigned {
	std::uint32_t function = NOT_FOUND;
	std::uint32_t count = 0;
};

/// A statement's assignment: the places of its tokens, `NOT_FOUND` where it has none.
struct Assignment {
	std::uint32_t op = NOT_FOUND;
	/// The variable at the start of what it writes to.
	std::uint32_t base = NOT_FOUND;
	/// The node's transform property that it writes.
	std::uint32_t property = NOT_FOUND;
	/// Whether what it writes to has an index before that property.
	bool indexed = false;
	/// Whether it writes a property of another object that the script does not declare: no change to the variable.
	bool foreign = false;
	/// The first property in what it writes to that is no part of a value.
	std::uint32_t member = NOT_FOUND;
};

/// A variable that a token names.
struct Found {
	/// Null for a name that the script does not declare.
	const Variable *variable = nullptr;
	/// Set for a local.
	const Local *local = nullptr;
	std::uint64_t key = 0;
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

/// What is found of whether a step rests on the time alone.
struct TimeStep {
	/// The name number of the variable that is stepped, or `NOT_FOUND`.
	std::uint32_t target = NOT_FOUND;
	bool has_delta = false;
	std::uint32_t tokens_left = MOST_STEP_TOKENS;
	/// The locals already followed, by name number.
	std::vector<std::uint32_t> followed;
	/// The members it rests on, which nothing but the script's setup may write.
	std::vector<std::uint64_t> members;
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
			tokens_(text.tokens), statements_(text.statements), out_(out) {}

	void read() {
		intern_names();
		match_brackets();
		number_classes();
		read_declarations();
		infer_members();
		const std::uint32_t count = static_cast<std::uint32_t>(bodies_.size());
		for (std::uint32_t index = 0; index < count; ++index) {
			read_function(index);
		}
		link_called_loops();
		drop_steered_steps();
		find_per_frame();
	}

private:
	using Event = StaticRead::Event;
	using Access = StaticRead::Access;

	/// Where a function is, beside its public description.
	struct Body {
		std::uint32_t statement = 0;
		std::uint32_t owner = 0;
	};

	struct OpenLoop {
		/// The statement past its block.
		std::uint32_t end = 0;
		/// What it runs over (`loop_key`), or `NOT_FOUND`.
		std::uint32_t key = NOT_FOUND;
		bool writes_node = false;
		/// Whether a `break` or a `continue` in it has been read.
		bool exits = false;
	};

	struct OpenScope {
		std::uint32_t site = 0;
		std::uint32_t indent = 0;
		/// The line of the last deeper end after it, 0 for none.
		std::uint32_t early_end = 0;
	};

	/// A member whose type is its value's: its key, its class, its name's token and the end of its statement's.
	struct InferredMember {
		std::uint64_t key = 0;
		std::uint32_t owner = 0;
		std::uint32_t name = 0;
		std::uint32_t end = 0;
	};

	/// A loop that may run over what a loop around a call of its function does.
	struct PendingLoop {
		std::uint32_t event = 0;
		std::uint32_t function = 0;
		std::uint32_t key = 0;
	};

	/// A step that rests on the time alone where no other function but the script's setup writes `members`.
	struct PendingStep {
		std::uint32_t event = 0;
		std::uint32_t function = 0;
		std::vector<std::uint64_t> members;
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
		// Of values, or of what is not known, it is a container all the same.
		Type type = class_written(inner, end);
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
			return Type{ TypeKind::ENGINE, result->type, result->elements, false, 0 };
		}
		if (result->gives == EngineGives::ANYTHING) {
			return ANY_CONTAINER;
		}
		return result->elements ? VALUE_ARRAY : A_VALUE;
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
			return Type{ on.kind, on.engine, true, false, on.owner };
		}
		if (name == "keys" || name == "map") {
			return ANY_CONTAINER;
		}
		// A packed array gives values alone.
		const bool value = is_one_of(CONTAINER_FACTS, name) || (on.kind == TypeKind::VALUE && is_value_method(name));
		return value ? A_VALUE : Type{};
	}

	/// The type of what the method or the property at `name` gives on an object of the script's class at `owner`.
	Type inner_member_type(std::uint32_t owner, std::uint32_t name, bool called) const {
		for (std::size_t link = 0; link < MOST_LINKS; ++link) {
			const std::uint64_t key = pair_key(owner, ids_[name]);
			if (called) {
				const auto function = by_owner_.find(key);
				if (function != by_owner_.end()) {
					return returns_[function->second];
				}
			} else {
				const auto member = members_.find(key);
				if (member != members_.end()) {
					return variable_type(member->second);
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
					return VALUE_ARRAY;
				}
				if (is_maths_function(text) || (is_general_function(text) && !is_one_of(ANY_GIVING, text))) {
					return A_VALUE;
				}
			}
			return member_type(bases_[owner_], at, true);
		}
		const Found found = find(at, first);
		if (found.variable != nullptr) {
			return variable_type(*found.variable);
		}
		if (text == "true" || text == "false") {
			return A_VALUE;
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
			type = A_VALUE;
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
			} else if (here.kind == TokenKind::OPERATOR) {
				value = value || is_one_of(VALUE_OPERATORS, here.text);
				adds = adds || here.is("+");
			}
		}
		if (value) {
			return A_VALUE;
		}
		if (adds) {
			return sum_type(first, end, nested);
		}
		return cast == NOT_FOUND ? Type{} : type_written(cast, end);
	}

	/// The type of the sum of the tokens from `first` up to `end`, whose only operators outside brackets are `+`: a
	/// value where a part of it is known for one, else what may be an array of anything.
	Type sum_type(std::uint32_t first, std::uint32_t end, std::size_t nested) const {
		std::uint32_t start = first;
		for (std::uint32_t at = first; at < end; ++at) {
			if (opens_bracket(token(at)) && matches_[at] != NOT_FOUND) {
				at = matches_[at];
			} else if (token(at).is("+")) {
				if (type_of(start, at, nested + 1).is_object_of(TypeKind::VALUE)) {
					return A_VALUE;
				}
				start = at + 1;
			}
		}
		return type_of(start, end, nested + 1).is_object_of(TypeKind::VALUE) ? A_VALUE : ANY_CONTAINER;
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
				ids_[at] = known.try_emplace(tokens_[at].text, next).first->second;
			}
		}
		locals_.resize(known.size());
		assigned_.resize(known.size());
	}

	/// Gives each inner class its owner number, in the order that `read_declarations` meets them, by its name: 0 for a
	/// name that two of them have.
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
				index = std::max(statement.block_end, index + 1);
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
			if (is_keyword(head, statement.end, "static")) {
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
		bodies_.push_back(Body{ statement, owner });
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
		node_written_ = false;
		returned_ = false;
		unbased_ = 0;
		const std::uint32_t header = bodies_[index].statement;
		const std::uint32_t end = statements_[header].block_end;
		declare_parameters(head_of(statements_[header]), statements_[header].end);
		for (std::uint32_t at = header + 1; at < end; ++at) {
			const Assignment assignment = assignment_of(statements_[at]);
			if (assignment.base != NOT_FOUND) {
				Assigned &assigned = assigned_[ids_[assignment.base]];
				if (assigned.function != function_) {
					assigned = Assigned{ function_, 0 };
				}
				++assigned.count;
			} else if (assignment.op != NOT_FOUND) {
				++unbased_;
			}
		}
		for (std::uint32_t at = header + 1; at < end; ++at) {
			while (!open_loops_.empty() && open_loops_.back().end <= at) {
				close_loop();
			}
			read_statement(at);
		}
		while (!open_loops_.empty()) {
			close_loop();
		}
		for (const OpenScope &open : open_scopes_) {
			ScopeSite &site = out_.scopes_[open.site];
			site.closed = open.early_end != 0;
			site.lines.last = site.closed ? open.early_end : out_.functions_[index].lines.last;
		}
		open_scopes_.clear();
	}

	/// Declares the local at `name`, whose value is of the tokens from `value` up to `value_end`.
	void declare(std::uint32_t name, const Variable &variable, LocalKind kind, bool in_loop,
			std::uint32_t value = NOT_FOUND, std::uint32_t value_end = NOT_FOUND) {
		Local local;
		local.variable = variable;
		local.function = function_;
		local.kind = kind;
		local.in_loop = in_loop;
		local.value = value;
		local.value_end = value_end;
		locals_[ids_[name]] = local;
	}

	/// Declares the parameters of the function or lambda whose `func` (or `static func`) is at `from`. A lambda as a
	/// default value ends the list, so that lambdas inside lambdas are each read once.
	void declare_parameters(std::uint32_t from, std::uint32_t end) {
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
					declare(start, variable, LocalKind::PARAMETER, false);
					locals_[ids_[start]].delta =
							(steps && is_first) || token(start).is("delta") || token(start).is("_delta");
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
		auto member = members_.find(pair_key(owner_, id));
		if (member == members_.end() && owner_ != 0) {
			// An inner class sees the script's constants, not its members.
			member = members_.find(pair_key(0, id));
			if (member != members_.end() && !member->second.constant) {
				member = members_.end();
			}
		}
		if (member != members_.end()) {
			out.variable = &member->second;
			out.key = pair_key(owner_, id);
		}
		return out;
	}

	/// The property at `at` of an object, in the statement from `first`: not a part of a value, a call or a variable.
	bool is_property(std::uint32_t at, std::uint32_t first, std::uint32_t end) const {
		return is_name(at, end) && is_before(at, 1, first, ".") && !is_own(at, first) && !is_at(at + 1, end, "(") &&
				!is_one_of(VALUE_PARTS, token(at).text);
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
			if (depth == 0 && out.member == NOT_FOUND && is_property(at, head, end)) {
				out.member = at;
			}
			if (opens_bracket(here)) {
				out.indexed = out.indexed || (depth == 0 && here.is("[") && out.property == NOT_FOUND);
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

	/// Whether the statement is an arm of a `match`.
	bool is_arm(const Statement &statement) const {
		if (!statement.opens_block || statement.continuation || statement.parent == NO_STATEMENT) {
			return false;
		}
		const Statement &parent = statements_[statement.parent];
		return is_keyword(head_of(parent), parent.end, "match");
	}

	void read_statement(std::uint32_t index) {
		const Statement &statement = statements_[index];
		const std::uint32_t end = statement.end;
		const std::uint32_t head = head_of(statement);
		std::uint32_t from = head;
		std::uint32_t declared = NOT_FOUND;
		std::uint32_t typed_value = NOT_FOUND;
		OpenLoop loop;
		const bool is_for = is_keyword(head, end, "for");
		is_arm_ = is_arm(statement);
		if (is_arm_) {
			add_event(Event::BRANCH, statement.line);
		}
		if (is_for) {
			from = read_for(statement, head, loop);
		} else if (is_keyword(head, end, "while")) {
			add_loop(statement, head + 1);
			open_loops_.push_back(OpenLoop{ statement.block_end, NOT_FOUND, false, false });
		} else if ((is_keyword(head, end, "var") || is_keyword(head, end, "const")) && is_name(head + 1, end)) {
			declared = head + 1;
			Declaration declaration = variable_at(head, end);
			if (infers(declared, end, declaration.variable.constant)) {
				declaration.variable.type = inferred_type(declared, end);
			}
			declare(declared, declaration.variable, LocalKind::LOCAL, !open_loops_.empty(), declaration.value, end);
			if (declaration.variable.typed_container) {
				typed_value = declaration.value;
			}
		} else if (is_keyword(head, end, "return") && head + 1 < end) {
			add_event(Event::RETURN_VALUE, statement.line);
			const Type &returned = returns_[function_];
			if (returned.elements && returned.kind != TypeKind::UNKNOWN) {
				typed_value = head + 1;
			}
		}

		const Assignment assignment = assignment_of(statement);
		if (assignment.base != NOT_FOUND && assignment.op == assignment.base + 1 && token(assignment.op).is("=")) {
			const Found found = find(assignment.base, head);
			if (found.variable != nullptr && found.variable->typed_container) {
				typed_value = assignment.op + 1;
			}
		} else if (assignment.member != NOT_FOUND) {
			// The property of another object may have a type.
			typed_value = assignment.op + 1;
		}
		read_time_step(statement, head, assignment);
		scan(statement, from, declared, typed_value, assignment);

		if (is_for) {
			open_loops_.push_back(loop);
			if (loop.key != NOT_FOUND) {
				++open_keys_[loop.key];
			}
		}
	}

	void add_loop(const Statement &statement, std::uint32_t iterated) {
		add_event(Event::LOOP, statement.line);
		ScriptLoop loop;
		loop.lines = LineRange{ statement.line, statements_[statement.block_end - 1].last_line };
		loop.function = function_;
		loop.depth = static_cast<std::uint32_t>(open_loops_.size()) + 1;
		loop.iterated = source_of(iterated, statement.opens_block ? statement.end - 1 : statement.end);
		out_.loops_.push_back(std::move(loop));
	}

	void close_loop() {
		if (open_loops_.back().key != NOT_FOUND) {
			--open_keys_[open_loops_.back().key];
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
		add_loop(statement, from);
		loop.end = statement.block_end;
		loop.key = loop_key(from, end);
		if (is_name(head + 1, in)) {
			Variable variable;
			if (is_at(head + 2, in, ":")) {
				variable = declaration_at(head + 1, in).variable;
			} else {
				const std::uint32_t name = is_at(from, end, "self") && is_at(from + 1, end, ".") ? from + 2 : from;
				if (name + 1 == end && is_name(name, end)) {
					const Found found = find(name, from);
					variable.untyped = found.variable != nullptr &&
							(found.variable->untyped || found.variable->container);
				}
				variable.type = element_of(type_of(from, end), true);
			}
			declare(head + 1, variable, LocalKind::LOOP, true, from, end);
		}
		if (loop.key != NOT_FOUND) {
			const auto open = open_keys_.find(loop.key);
			if (open != open_keys_.end() && open->second > 0) {
				add_event(Event::NESTED_SAME, statement.line);
			} else {
				pending_.push_back(PendingLoop{ static_cast<std::uint32_t>(out_.events_.size()), function_, loop.key });
				add_event(Event::NONE, statement.line);
			}
		}
		return from;
	}

	/// The end of a `range()` whose arguments are the tokens from `first` up to `end`: its only argument, or its
	/// second.
	std::pair<std::uint32_t, std::uint32_t> range_end(std::uint32_t first, std::uint32_t end) const {
		std::uint32_t depth = 0;
		std::uint32_t start = first;
		bool second = false;
		for (std::uint32_t at = first; at < end; ++at) {
			if (opens_bracket(token(at))) {
				++depth;
			} else if (closes_bracket(token(at))) {
				depth -= depth > 0 ? 1U : 0U;
			} else if (depth == 0 && token(at).is(",")) {
				if (second) {
					return { start, at };
				}
				second = true;
				start = at + 1;
			}
		}
		return { start, end };
	}

	/// A number for what a `for` runs over, the same for the same words of the same variables (`Mark::NESTED_SAME`), or
	/// `NOT_FOUND` where the script does not show that it is a container or the size of one.
	std::uint32_t loop_key(std::uint32_t first, std::uint32_t end) {
		if (is_at(first, end, "range") && is_at(first + 1, end, "(") && token(end - 1).is(")")) {
			std::tie(first, end) = range_end(first + 2, end - 1);
		}
		if (end >= first + 3 && token(end - 1).is("1") && token(end - 2).is("-")) {
			end -= 2;
		}
		// Only what holds elements has a `len`.
		bool holds = false;
		if (is_at(first, end, "len") && is_at(first + 1, end, "(") && token(end - 1).is(")")) {
			first += 2;
			--end;
			holds = true;
		}
		if (end >= first + 5 && token(end - 1).is(")") && token(end - 2).is("(") && token(end - 4).is(".") &&
				(token(end - 3).is("size") || token(end - 3).is("keys") || token(end - 3).is("values"))) {
			end -= 4;
		}
		if (first >= end || !(holds || type_of(first, end).elements)) {
			return NOT_FOUND;
		}
		if (is_at(first, end, "self") && is_at(first + 1, end, ".")) {
			first += 2;
		}
		std::string words = std::to_string(owner_);
		for (std::uint32_t at = first; at < end; ++at) {
			words += ' ';
			words += token(at).text;
			if (is_mention(at, first, end)) {
				// Two variables of one name are not the same list.
				words += '#';
				words += std::to_string(find(at, first).key);
			}
		}
		const std::uint32_t next = static_cast<std::uint32_t>(loop_keys_.size());
		return loop_keys_.try_emplace(std::move(words), next).first->second;
	}

	/// The amount that the `=` of `assignment` adds to what it writes to, or takes from it, and that alone but for a
	/// wrap around it: the places of its tokens, both `NOT_FOUND` where the value is anything else.
	std::pair<std::uint32_t, std::uint32_t> added_amount(std::uint32_t end, const Assignment &assignment) const {
		constexpr std::pair<std::uint32_t, std::uint32_t> NONE{ NOT_FOUND, NOT_FOUND };
		std::uint32_t at = assignment.op + 1;
		if (is_name(at, end) && is_one_of(WRAPS, token(at).text) && is_at(at + 1, end, "(") &&
				past_brackets(at + 1, end) == end && token(end - 1).is(")")) {
			at += 2;
			std::uint32_t depth = 0;
			const std::uint32_t closing = end - 1;
			for (end = at; end < closing && !(depth == 0 && token(end).is(",")); ++end) {
				if (opens_bracket(token(end))) {
					++depth;
				} else if (closes_bracket(token(end))) {
					depth -= depth > 0 ? 1U : 0U;
				}
			}
		}
		if (is_at(at, end, "self") && is_at(at + 1, end, ".")) {
			at += 2;
		}
		for (std::uint32_t target = assignment.base; target < assignment.op; ++target, ++at) {
			if (!is_at(at, end, token(target).text)) {
				return NONE;
			}
		}
		if (!is_at(at, end, "+") && !is_at(at, end, "-")) {
			return NONE;
		}
		return { at + 1, end };
	}

	/// Whether the statement runs each time that its function does, or once for each element of its loops: in no other
	/// block, and with nothing before it that may leave.
	bool is_certain(const Statement &statement) const {
		if (returned_ ||
				std::any_of(open_loops_.begin(), open_loops_.end(), [](const OpenLoop &loop) { return loop.exits; })) {
			return false;
		}
		const std::uint32_t header = bodies_[function_].statement;
		std::uint32_t parent = statement.parent;
		while (parent != header) {
			if (parent == NO_STATEMENT || !is_keyword(head_of(statements_[parent]), statements_[parent].end, "for")) {
				return false;
			}
			parent = statements_[parent].parent;
		}
		return true;
	}

	/// Counts the statement where it steps a value that is a function of time (`Mark::TIME_STEPPED`), once the rest of
	/// the script has nothing against it (`drop_steered_steps`).
	void read_time_step(const Statement &statement, std::uint32_t head, const Assignment &assignment) {
		TimeStep step;
		if (!is_certain(statement) || !steps_time(head, statement.end, assignment, step)) {
			return;
		}
		pending_steps_.push_back(PendingStep{
				static_cast<std::uint32_t>(out_.events_.size()), function_, std::move(step.members) });
		add_event(Event::TIME_STEP, statement.line);
	}

	/// Whether the statement steps a value by an amount that rests on the time alone, as far as its function shows.
	/// `step` takes the members it rests on.
	bool steps_time(std::uint32_t head, std::uint32_t end, const Assignment &assignment, TimeStep &step) const {
		if (assignment.op != NOT_FOUND) {
			return assigns_step(head, end, assignment, step);
		}
		if (head >= end || token(head).kind == TokenKind::KEYWORD) {
			return false;
		}
		for (std::uint32_t at = head; at < end; ++at) {
			if (!is_name(at, end) || !is_at(at + 1, end, "(") || !is_one_of(STEPPING_METHODS, token(at).text)) {
				continue;
			}
			if (!callee_of(at, head).engine) {
				return false;
			}
			if (is_before(at, 1, head, ".") && !is_own(at, head)) {
				const std::uint32_t start = chain_start(at - 2, head);
				if (start == NOT_FOUND || !is_name(start, end)) {
					return false;
				}
				const bool own = token(start).is("self") && is_at(start + 1, end, ".");
				step.target = ids_[own ? start + 2 : start];
			}
			return rests_on_time(at + 2, past_brackets(at + 1, end) - 1, step) && step.has_delta;
		}
		return false;
	}

	/// `steps_time` for an assignment.
	bool assigns_step(std::uint32_t head, std::uint32_t end, const Assignment &assignment, TimeStep &step) const {
		const Token &op = token(assignment.op);
		const bool sets = op.is("=");
		if (!sets && !op.is("+=") && !op.is("-=")) {
			return false;
		}
		if (assignment.base == NOT_FOUND) {
			// `$Wheel.rotation.y += delta`, where nothing else that starts with no variable is assigned.
			return !sets && unbased_ == 1 && rests_on_time(assignment.op + 1, end, step) && step.has_delta;
		}
		step.target = ids_[assignment.base];
		if (assigned_[step.target].count != 1) {
			return false;
		}
		const Found found = find(assignment.base, head);
		if (found.local != nullptr) {
			// A local of its own starts afresh each time; one that stands for an object does not.
			if (!assignment.foreign) {
				return false;
			}
		} else if (found.variable != nullptr) {
			step.members.push_back(found.key);
		} else if (!bases_[owner_].is_object_of(TypeKind::ENGINE)) {
			// The script that it extends may set it too.
			return false;
		}
		std::uint32_t from = assignment.op + 1;
		std::uint32_t last = end;
		if (sets) {
			std::tie(from, last) = added_amount(end, assignment);
			// Past the amount is the range that a wrap keeps it in.
			if (from == NOT_FOUND || !rests_on_time(last, end, step)) {
				return false;
			}
			step.has_delta = false;
		}
		return rests_on_time(from, last, step) && step.has_delta;
	}

	/// Whether nothing in the tokens from `first` up to `end` says that they rest on more than the time and what the
	/// script's setup made: not on what is stepped, nor on a local whose value does, nor on another object, a node's
	/// place, or a call that may read either. `step` takes what it finds.
	bool rests_on_time(std::uint32_t first, std::uint32_t end, TimeStep &step) const {
		for (std::uint32_t at = first; at < end; ++at) {
			if (step.tokens_left == 0) {
				return false;
			}
			--step.tokens_left;
			const Token &here = token(at);
			if (here.kind == TokenKind::KEYWORD || here.kind == TokenKind::NODE_PATH) {
				return false;
			}
			if (here.kind != TokenKind::NAME || (here.is("self") && is_at(at + 1, end, "."))) {
				continue;
			}
			if (is_at(at + 1, end, "(")) {
				if (here.is("get_process_delta_time") || here.is("get_physics_process_delta_time")) {
					step.has_delta = true;
				} else if (!is_steady_call(at, first)) {
					return false;
				}
			} else if (!is_mention(at, first, end)) {
				if (!starts_with_capital(here.text) && !receiver_type(at, first).is_value()) {
					return false;
				}
			} else if (!is_steady_variable(at, first, step)) {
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
					!is_one_of(ELEMENT_DISPATCHES, name) && receiver_type(at, first).is_value();
		}
		return own_callee(at, first).function == NOT_FOUND &&
				(is_maths_function(name) || is_value_type(name) || is_one_of(NUMBER_TYPES, name) || name == "len" ||
						name == "range");
	}

	/// Whether the variable at `at` rests on the time alone (`rests_on_time`).
	bool is_steady_variable(std::uint32_t at, std::uint32_t first, TimeStep &step) const {
		const std::uint32_t id = ids_[at];
		if (id == step.target || assigned_[id].function == function_) {
			return false;
		}
		const Found found = find(at, first);
		if (found.variable == nullptr) {
			// A constant or a class; any other name is a variable of what it extends, which may change.
			return starts_with_capital(token(at).text);
		}
		if (found.local == nullptr) {
			if (!found.variable->constant) {
				step.members.push_back(found.key);
			}
			return !found.variable->accessor;
		}
		if (found.local->delta) {
			step.has_delta = true;
			return true;
		}
		if (std::find(step.followed.begin(), step.followed.end(), id) != step.followed.end()) {
			return true;
		}
		step.followed.push_back(id);
		return found.local->value != NOT_FOUND && rests_on_time(found.local->value, found.local->value_end, step);
	}

	/// Counts what the statement's tokens from `from` hold.
	void scan(const Statement &statement, std::uint32_t from, std::uint32_t declared, std::uint32_t typed_value,
			const Assignment &assignment) {
		const std::uint32_t first = statement.first;
		const std::uint32_t end = statement.end;
		const std::size_t uses_before = out_.uses_.size();
		bool draws = draws_;
		for (std::uint32_t at = from; at < end; ++at) {
			const Token &here = token(at);
			if (here.kind == TokenKind::NODE_PATH) {
				add_event(Event::NODE_LOOKUP, here.line);
				add_event(Event::ENGINE_CALL, here.line);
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
						draws = read_call(at, first, end) || draws;
					}
				} else if (is_mention(at, first, end)) {
					read_mention(at, first, end, at == declared, assignment);
				} else {
					read_property(at, first, assignment);
				}
			} else if (here.kind == TokenKind::OPERATOR) {
				if (at == assignment.op) {
					draws = read_assignment(first, assignment) || draws;
				}
				read_operator(at, first, end, typed_value, assignment);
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
		if (here.is("if") || here.is("elif")) {
			add_event(Event::BRANCH, here.line);
		} else if (here.is("func")) {
			declare_parameters(at, end);
		} else if (here.is("return") || here.is("await")) {
			returned_ = true;
		} else if ((here.is("break") || here.is("continue")) && !open_loops_.empty()) {
			open_loops_.back().exits = true;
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
			// A class or a constant starts with a capital; any other name is the engine's or the script's that this
			// one extends.
			const std::string_view text = token(at).text;
			if (!starts_with_capital(text) && !is_one_of(NO_VARIABLES, text)) {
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
		if (found.variable->untyped && !open_loops_.empty()) {
			add_event(Event::UNTYPED_USE, token(at).line);
		}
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

	/// Counts a read or a write of the property at `at` of another object, the engine's or what may be. A constant, a
	/// part of a value and a variable that an inner class of this script declares are none; one of those that runs
	/// code of its own is an unread call.
	void read_property(std::uint32_t at, std::uint32_t first, const Assignment &assignment) {
		if (at == assignment.property || starts_with_capital(token(at).text)) {
			return; // `read_assignment` counts the first.
		}
		const Type on = receiver_type(at, first);
		if (on.is_value()) {
			return;
		}
		if (on.is_object_of(TypeKind::SCRIPT) && on.owner != 0) {
			const auto member = members_.find(pair_key(on.owner, ids_[at]));
			if (member != members_.end()) {
				if (member->second.accessor) {
					add_unread(at, first);
				}
				return;
			}
		}
		add_event(Event::ACCESS, token(at).line);
	}

	/// Whether the variable at `at` stands for one element, so that a write to its node is a node for each element
	/// (`Mark::NODE_PER_ELEMENT`).
	bool is_element(std::uint32_t at, std::uint32_t first) const {
		const Found found = find(at, first);
		return found.local != nullptr && (open_loops_.empty() || found.local->in_loop);
	}

	/// Counts a write to a node once a loop, or once a function outside any.
	void add_node_write(std::uint32_t line) {
		bool &written = open_loops_.empty() ? node_written_ : open_loops_.back().writes_node;
		if (!written) {
			written = true;
			add_event(Event::NODE_WRITE, line);
		}
	}

	/// Counts an assignment to the member at `name`, on an object of the type `on`, as a call into the engine where that
	/// has `setter`, or as what may be one; true for the first.
	bool add_engine_write(std::uint32_t name, const Type &on, std::string_view setter) {
		if (on.is_value()) {
			return false;
		}
		const bool has_it = on.is_object_of(TypeKind::ENGINE) && engine_class_has(on.engine, setter);
		add_event(has_it ? Event::ENGINE_CALL : Event::NAMED_WRITE, token(name).line);
		return has_it;
	}

	/// Counts an assignment's write to a node, to a `MultiMesh`'s buffer or to what this script does not declare; true
	/// for the second.
	bool read_assignment(std::uint32_t first, const Assignment &assignment) {
		const std::uint32_t line = token(assignment.op).line;
		if (assignment.property != NOT_FOUND) {
			const bool placed = add_engine_write(assignment.property, receiver_type(assignment.property, first),
					std::string(SETTER) + std::string(token(assignment.property).text));
			if (placed &&
					(assignment.indexed || (assignment.base != NOT_FOUND && is_element(assignment.base, first)))) {
				add_node_write(line);
			}
		}
		if (assignment.member != NOT_FOUND) {
			const Type on = receiver_type(assignment.member, first);
			if (!on.is_value() && !on.is_object_of(TypeKind::ENGINE)) {
				// Whoever else holds the object may read it.
				add_outside_write(assignment.member);
			}
		} else if (assignment.base != NOT_FOUND && find(assignment.base, first).variable == nullptr) {
			add_outside_write(assignment.base);
		}
		if (is_before(assignment.op, 1, first, "buffer") && is_before(assignment.op, 2, first, ".") &&
				is_multimesh(receiver_type(assignment.op - 1, first))) {
			add_event(Event::ENGINE_CALL, line);
			add_event(Event::INSTANCE_BUFFER, line);
			return true;
		}
		return false;
	}

	static bool is_multimesh(const Type &on) {
		return on.is_object_of(TypeKind::ENGINE) && engine_class("MultiMesh") == on.engine;
	}

	/// Whether the array or the dictionary written at `at` is a whole argument of a call whose parameter may have a
	/// type, which would be the literal's too.
	bool is_given_away(std::uint32_t at, std::uint32_t first) const {
		const std::uint32_t open = inside_[at];
		if (open == NOT_FOUND || open <= first || !token(open).is("(") || (at != open + 1 && !token(at - 1).is(",")) ||
				!is_name(open - 1, open)) {
			return false;
		}
		const std::string_view name = token(open - 1).text;
		if (is_before(open - 1, 1, first, ".")) {
			return !receiver_type(open - 1, first).is_value();
		}
		return !is_value_type(name) && !is_maths_function(name) && !is_general_function(name);
	}

	void read_operator(std::uint32_t at, std::uint32_t first, std::uint32_t end, std::uint32_t typed_value,
			const Assignment &assignment) {
		const Token &here = token(at);
		const bool after_operand = at > first && ends_operand(token(at - 1));
		const bool before_text = at + 1 < end && token(at + 1).kind == TokenKind::STRING;
		if (here.is("[") || here.is("{")) {
			if (!after_operand && !is_arm_ && at != typed_value && !is_given_away(at, first)) {
				add_event(Event::CONTAINER, here.line);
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
			add_event(text ? Event::STRING : Event::ARITHMETIC, here.line);
		} else if (after_operand && is_one_of(ARITHMETIC_OPERATORS, here.text)) {
			const bool after_text = token(at - 1).kind == TokenKind::STRING;
			const bool text = (here.is("%") && after_text) || (here.is("+") && (after_text || before_text));
			add_event(text ? Event::STRING : Event::ARITHMETIC, here.line);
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
		std::size_t looked = 0;
		for (auto loop = open_loops_.rbegin(); loop != open_loops_.rend() && looked < CALLER_LOOPS; ++loop, ++looked) {
			if (loop->key != NOT_FOUND) {
				called_under_.insert(pair_key(callee, loop->key));
			}
		}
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
	bool read_call(std::uint32_t at, std::uint32_t first, std::uint32_t end) {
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
			read_value_call(at, first, end);
			return false;
		}
		if (!member && read_global_call(name, line)) {
			return false;
		}
		if (!callee.engine) {
			// On an object of no known class, or of a class that this script does not show, a name says nothing.
			add_unread(at, first, is_engine_method(name) ? Event::NAMED_CALL : Event::UNREAD_CALL);
			return false;
		}
		add_event(Event::ENGINE_CALL, line);
		if (!own && places_node(name) &&
				(token(at - 2).is("]") || (is_mention(at - 2, first, end) && is_element(at - 2, first)))) {
			add_node_write(line);
		}
		if (is_one_of(LOOKUPS, name)) {
			add_event(Event::NODE_LOOKUP, line);
		} else if (is_one_of(PIXEL_CALLS, name)) {
			add_event(Event::PIXEL, line);
		} else if (name == "duplicate" || name == "instantiate") {
			add_event(Event::ALLOCATION, line);
		} else if (is_one_of(INSTANCE_SETTERS, name)) {
			add_event(Event::INSTANCE, line);
			return true;
		} else if (is_one_of(INSTANCE_BUFFERS, name) && (name.starts_with("multimesh_") || is_multimesh(on))) {
			add_event(Event::INSTANCE_BUFFER, line);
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
		add_event(Event::ALLOCATION, line);
		const bool inner = on.is_object_of(TypeKind::SCRIPT) && on.owner != 0;
		const Callee made = inner ? callee_in(on.owner, init_id_, "_init") : Callee{};
		if (made.function != NOT_FOUND) {
			add_call(made.function, line);
		}
		if (made.known || on.is_object_of(TypeKind::ENGINE)) {
			add_event(Event::OTHER_CALL, line);
		} else {
			add_unread(at, first);
		}
	}

	/// Counts a call of a global function or a constructor; false for any other.
	bool read_global_call(std::string_view name, std::uint32_t line) {
		if (is_maths_function(name)) {
			add_event(Event::ARITHMETIC, line);
			return true;
		}
		if (!is_value_type(name) && !is_one_of(NUMBER_TYPES, name) && !is_general_function(name)) {
			return false;
		}
		add_event(Event::OTHER_CALL, line);
		if (name == "str") {
			add_event(Event::STRING, line);
		} else if (name == "Array" || name == "Dictionary") {
			add_event(Event::CONTAINER, line);
		}
		return true;
	}

	/// Counts a call of the method at `at` on a built-in value. One that runs a callable for each element is an unread
	/// call.
	void read_value_call(std::uint32_t at, std::uint32_t first, std::uint32_t end) {
		const std::string_view name = token(at).text;
		const std::uint32_t line = token(at).line;
		if (is_one_of(ELEMENT_DISPATCHES, name)) {
			add_unread(at, first);
			return;
		}
		add_event(Event::OTHER_CALL, line);
		if (is_one_of(TEXT_METHODS, name)) {
			add_event(Event::STRING, line);
		} else if (is_one_of(GROWING_METHODS, name) && is_mention(at - 2, first, end)) {
			const Found found = find(at - 2, first);
			if (found.variable != nullptr && found.variable->container) {
				add_event(Event::CONTAINER, line);
			}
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
			end_scope(called.line, statement.indent);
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
		open_scopes_.push_back(OpenScope{ static_cast<std::uint32_t>(out_.scopes_.size()), statement.indent, 0 });
		out_.scopes_.push_back(std::move(site));
	}

	/// An end on `line` closes the innermost open scope where that is no less deep, and with a deeper one every other
	/// deeper one, since those are alternatives. Past a scope that is less deep, it is an early exit.
	void end_scope(std::uint32_t line, std::uint32_t indent) {
		if (open_scopes_.empty()) {
			return;
		}
		if (open_scopes_.back().indent < indent) {
			open_scopes_.back().early_end = line;
			return;
		}
		const bool deeper = open_scopes_.back().indent > indent;
		do {
			ScopeSite &site = out_.scopes_[open_scopes_.back().site];
			site.lines.last = line;
			site.closed = true;
			open_scopes_.pop_back();
		} while (deeper && !open_scopes_.empty() && open_scopes_.back().indent > indent);
	}

	// The whole script.

	void link_called_loops() {
		for (const PendingLoop &loop : pending_) {
			if (called_under_.contains(pair_key(loop.function, loop.key))) {
				out_.events_[loop.event].event = Event::NESTED_SAME_CALLED;
			}
		}
	}

	/// Takes back each step that rests on a member which the script writes elsewhere than in its setup: more than the
	/// time says what it is.
	void drop_steered_steps() {
		if (pending_steps_.empty()) {
			return;
		}
		/// The functions past the setup that write a member: the first, and whether there is another.
		struct Writers {
			std::uint32_t function = 0;
			bool several = false;
		};
		std::unordered_map<std::uint64_t, Writers> written;
		for (const StaticRead::Use &use : out_.uses_) {
			if (use.access == Access::WRITE && !is_one_of(SETUP_FUNCTIONS, out_.functions_[use.function].name)) {
				Writers &writers = written.try_emplace(use.variable, Writers{ use.function, false }).first->second;
				writers.several = writers.several || writers.function != use.function;
			}
		}
		for (const PendingStep &step : pending_steps_) {
			const bool steered =
					std::any_of(step.members.begin(), step.members.end(), [&written, &step](std::uint64_t member) {
						const auto writers = written.find(member);
						// The step's own function writes what it steps.
						return writers != written.end() &&
								(writers->second.several || writers->second.function != step.function);
					});
			if (steered) {
				out_.events_[step.event].event = Event::NONE;
			}
		}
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

	const std::vector<Token> &tokens_;
	const std::vector<Statement> &statements_;
	StaticRead &out_;

	/// Each token's name number, `NOT_FOUND` for one that is not a name.
	std::vector<std::uint32_t> ids_;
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
	std::vector<Body> bodies_;
	/// What each function gives, by its place, and what each class extends, by its owner number.
	std::vector<Type> returns_;
	std::vector<Type> bases_;
	std::vector<InferredMember> inferred_;
	std::unordered_map<std::uint64_t, std::uint32_t> by_owner_;
	std::unordered_map<std::string, std::uint32_t> loop_keys_;
	/// The loops that wait for every call to be known, and each (callee, loop key) that a call was made under.
	std::vector<PendingLoop> pending_;
	std::unordered_set<std::uint64_t> called_under_;
	std::vector<PendingStep> pending_steps_;

	// The function being read.
	std::uint32_t function_ = 0;
	std::uint32_t owner_ = 0;
	bool draws_ = false;
	bool node_written_ = false;
	/// Whether what was read of it so far may have left it, or waited.
	bool returned_ = false;
	/// How many of its assignments start with no variable.
	std::uint32_t unbased_ = 0;
	/// Whether the statement being read is an arm of a `match`, whose brackets are patterns.
	bool is_arm_ = false;
	/// By name number.
	std::vector<Local> locals_;
	std::vector<Assigned> assigned_;
	std::vector<OpenLoop> open_loops_;
	/// How many open loops run over each key.
	std::unordered_map<std::uint32_t, std::uint32_t> open_keys_;
	std::vector<OpenScope> open_scopes_;
};

StaticRead StaticRead::of(std::string_view source) {
	StaticRead out;
	const ScriptText text = read_gdscript(source);
	out.complete_ = text.complete;
	StaticReader(text, out).read();
	return out;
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
	Path path = path_alone(own);
	for (std::size_t index = 0; index < scopes_.size(); ++index) {
		const LineRange other = scopes_[index].lines;
		// One that ends where it does is another way to begin the same work. One elsewhere matters where the path calls
		// its function.
		const bool nested = other.first >= own.first && other.last < own.last;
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
			Event event = at->event;
			// A called function's `return` gives its value to the hot path itself.
			if (path.leaves_out(at->line) ||
					(how != Reached::NO && (path.lines.contains(at->line) || event == Event::RETURN_VALUE))) {
				continue;
			}
			if (event == Event::NESTED_SAME_CALLED && how == Reached::IN_LOOP) {
				event = Event::NESTED_SAME;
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
				of(Event::UNREAD_CALL) + of(Event::ARITHMETIC) + of(Event::BRANCH);
	};
	const std::uint32_t in_loops = operations(looped);
	const std::uint32_t whole = in_loops > 0 ? in_loops : operations(once);
	const auto share_of = [&once, &looped, in_loops, whole](Event event) {
		return share(in_loops > 0 ? looped(event) : once(event), whole);
	};

	Marks marks;
	const auto set = [&marks](Mark mark, double value) { marks.values[static_cast<std::size_t>(mark)] = value; };
	set(Mark::UNTYPED_IN_LOOP, looped(Event::UNTYPED_USE));
	set(Mark::VARIANT_CONTAINERS, all(Event::CONTAINER));
	set(Mark::STRING_BUILDING, all(Event::STRING));
	set(Mark::ENGINE_CALLS_IN_LOOP, looped(Event::ENGINE_CALL));
	set(Mark::POSSIBLE_ENGINE_CALLS_IN_LOOP,
			looped(Event::NAMED_CALL) + looped(Event::NAMED_WRITE) + looped(Event::ACCESS));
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
	return marks;
}

} // namespace gubbins::advisor
