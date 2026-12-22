#include "modules/advisor/logic/kernel_check.h"

#include <algorithm>
#include <charconv>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "modules/advisor/logic/expression.h"

namespace gubbins::advisor {

namespace {

/// The types whose values are their own: to read, to copy or to call one changes nothing else. Texts are left out, and
/// so are an `AABB`, for which the probe has no answer, and all that holds a reference.
constexpr std::array<std::string_view, 17> VALUE_TYPES{ "Basis", "Color", "Plane", "Projection", "Quaternion", "Rect2",
	"Rect2i", "Transform2D", "Transform3D", "Vector2", "Vector2i", "Vector3", "Vector3i", "Vector4", "Vector4i", "bool",
	"float" };
constexpr std::string_view INTEGER = "int";

constexpr std::array<std::string_view, 9> PACKED_ARRAYS{ "PackedByteArray", "PackedColorArray", "PackedFloat32Array",
	"PackedFloat64Array", "PackedInt32Array", "PackedInt64Array", "PackedVector2Array", "PackedVector3Array",
	"PackedVector4Array" };

/// The functions of the global scope that give the same result for the same values and do nothing else. Those that
/// draw random numbers are left out: they share one state.
constexpr auto PURE_FUNCTIONS = std::to_array<std::string_view>({ "abs", "absf", "absi", "acos", "acosh", "angle_difference",
	"asin", "asinh", "atan", "atan2", "atanh", "bezier_derivative", "bezier_interpolate", "ceil", "ceilf", "ceili",
	"clamp", "clampf", "clampi", "cos", "cosh", "cubic_interpolate", "cubic_interpolate_angle", "db_to_linear",
	"deg_to_rad", "ease", "exp", "floor", "floorf", "floori", "fmod", "fposmod", "inverse_lerp", "is_equal_approx",
	"is_finite", "is_inf", "is_nan", "is_zero_approx", "lerp", "lerp_angle", "lerpf", "linear_to_db", "log", "max", "maxf",
	"maxi", "min", "minf", "mini", "move_toward", "nearest_po2", "pingpong", "posmod", "pow", "rad_to_deg", "remap",
	"rotate_toward", "round", "roundf", "roundi", "sign", "signf", "signi", "sin", "sinh", "smoothstep", "snapped",
	"snappedf", "snappedi", "sqrt", "step_decimals", "tan", "tanh", "wrap", "wrapf", "wrapi" });

constexpr std::array<std::string_view, 4> CONSTANTS{ "INF", "NAN", "PI", "TAU" };
constexpr std::array<std::string_view, 2> CLOCKS{ "get_ticks_msec", "get_ticks_usec" };
constexpr std::array<std::string_view, 12> ASSIGNMENTS{ "%=", "&=", "**=", "*=", "+=", "-=", "/=", "<<=", "=", ">>=", "^=",
	"|=" };

constexpr std::string_view SCOPE_CLASS = "GubbinsScope";

/// How far a function's calls of others, and an index's locals, are followed.
constexpr std::size_t MOST_LINKS = 8;
/// The largest number that an index is worked out with.
constexpr std::int64_t MOST_INDEX = 1'000'000;

template <std::size_t Count>
bool is_one_of(const std::array<std::string_view, Count> &names, std::string_view name) {
	return !name.empty() && std::find(names.begin(), names.end(), name) != names.end();
}

bool is_value_type(std::string_view type) {
	return type == INTEGER || is_one_of(VALUE_TYPES, type);
}

/// A name that a function declares: a parameter, a loop's variable or a local.
struct Local {
	std::string_view name;
	/// Its statement, and the statement past those that see it.
	std::uint32_t statement = 0;
	std::uint32_t block_end = 0;
	enum class Kind : std::uint8_t { PARAMETER, LOOP, LOCAL } kind = Kind::LOCAL;
	/// The tokens of its first value, or none.
	std::uint32_t first = 0;
	std::uint32_t end = 0;
};

/// An index that is `times * i + (from ... to)`, with `i` the number of the turn.
struct Stripe {
	std::int64_t times = 0;
	std::int64_t from = 0;
	std::int64_t to = 0;

	/// Whether no two turns can have the same index.
	bool is_own() const { return times > 0 && from >= 0 && to < times; }
};

/// One use of an element of an array.
struct ElementUse {
	std::string_view array;
	std::string_view type;
	std::uint32_t statement = 0;
	/// The function it is in.
	std::uint32_t function = 0;
	/// Which elements it can be, or nothing where that is not known.
	std::optional<Stripe> stripe;
	bool writes = false;
	/// Whether each turn does it: it is in no block but a `for`.
	bool always = false;
};

class KernelChecker {
public:
	KernelChecker(const ScriptText &text, TypeProbe &types) : text_(text), types_(types) {}

	KernelProof check(LineRange lines) {
		if (!text_.complete || !find_path(lines)) {
			fail(first_);
			return finish();
		}
		now_ = function_;
		read_locals(function_);
		if (holds_unread(function_)) {
			fail(function_);
		}
		// The array may be given to the drawing past the path: every question is asked before the first answer.
		for (std::uint32_t at = function_ + 1; at < function_end(function_); ++at) {
			sink_of(at);
		}
		for (std::uint32_t at = first_; at < end_;) {
			at = outer_statement(at);
		}
		if (loop_ == NO_STATEMENT) {
			fail(first_);
		}
		return finish();
	}

private:
	// The script.

	const Token &token(std::uint32_t at) const { return text_.tokens[at]; }
	const Statement &statement(std::uint32_t at) const { return text_.statements[at]; }
	std::uint32_t head_of(std::uint32_t at) const { return statement_head(text_.tokens, statement(at)); }
	std::uint32_t function_end(std::uint32_t function) const { return statement(function).block_end; }

	bool is(std::uint32_t at, std::uint32_t end, std::string_view word) const {
		return at < end && token(at).kind != TokenKind::STRING && token(at).is(word);
	}
	bool is_name(std::uint32_t at, std::uint32_t end) const { return at < end && token(at).kind == TokenKind::NAME; }

	/// The function of the script itself that starts at the statement, or whose name is `name`: where its name is.
	std::uint32_t function_name(std::uint32_t at) const {
		if (statement(at).parent != NO_STATEMENT || statement(at).continuation) {
			return NOT_FOUND;
		}
		const std::uint32_t end = statement(at).end;
		std::uint32_t word = head_of(at);
		word += is(word, end, "static") ? 1U : 0U;
		return is(word, end, "func") && is_name(word + 1, end) ? word + 1 : NOT_FOUND;
	}

	std::uint32_t function_named(std::string_view name) const {
		for (std::uint32_t at = 0; at < text_.statements.size(); ++at) {
			if (const std::uint32_t word = function_name(at); word != NOT_FOUND && token(word).is(name)) {
				return at;
			}
		}
		return NO_STATEMENT;
	}

	/// Finds the path's statements and its function.
	bool find_path(LineRange lines) {
		const auto count = static_cast<std::uint32_t>(text_.statements.size());
		while (first_ < count && statement(first_).line < lines.first) {
			++first_;
		}
		end_ = first_;
		while (end_ < count && statement(end_).line <= lines.last) {
			++end_;
		}
		if (first_ < end_ && function_name(first_) != NOT_FOUND) {
			++first_;
		}
		if (first_ >= end_) {
			return false;
		}
		function_ = first_;
		while (statement(function_).parent != NO_STATEMENT) {
			function_ = statement(function_).parent;
		}
		return function_name(function_) != NOT_FOUND && end_ <= function_end(function_);
	}

	/// Whether the function holds what may run its code at another time, or let other code run between: a lambda, an
	/// `await`.
	bool holds_unread(std::uint32_t function) const {
		const std::uint32_t last = function_end(function);
		const std::uint32_t end = last < text_.statements.size() ? statement(last).first :
																   static_cast<std::uint32_t>(text_.tokens.size());
		for (std::uint32_t at = function_name(function); at < end; ++at) {
			if (token(at).kind == TokenKind::KEYWORD && (token(at).is("func") || token(at).is("await"))) {
				return true;
			}
		}
		return false;
	}

	/// Whether a parameter of the function has a default that is more than one number: a call that leaves the parameter
	/// out works it out, and it can call anything.
	bool has_worked_default(std::uint32_t function) const {
		const std::uint32_t end = statement(function).end;
		for (std::uint32_t at = function_name(function); at < end; ++at) {
			if ((is(at, end, "=") || is(at, end, ":=")) &&
					!(at + 2 < end && token(at + 1).kind == TokenKind::NUMBER && (is(at + 2, end, ",") || is(at + 2, end, ")")))) {
				return true;
			}
		}
		return false;
	}

	/// The first token from `first` up to `end`, in no bracket, that `wanted` takes, or `end`.
	template <typename Wanted>
	std::uint32_t find_outside(std::uint32_t first, std::uint32_t end, Wanted wanted) const {
		std::uint32_t depth = 0;
		for (std::uint32_t at = first; at < end; ++at) {
			if (closes_bracket(token(at))) {
				depth -= depth > 0 ? 1U : 0U;
			} else if (depth == 0 && wanted(token(at))) {
				return at;
			} else if (opens_bracket(token(at))) {
				++depth;
			}
		}
		return end;
	}
	std::uint32_t assignment_in(std::uint32_t at) const {
		return find_outside(statement(at).first, statement(at).end,
				[](const Token &here) { return here.kind == TokenKind::OPERATOR && is_one_of(ASSIGNMENTS, here.text); });
	}

	// What a function declares.

	void read_locals(std::uint32_t function) {
		if (!read_.insert(function).second) {
			return;
		}
		const std::uint32_t close = statement(function).end;
		const std::uint32_t last = function_end(function);
		std::uint32_t depth = 0;
		for (std::uint32_t at = function_name(function) + 1; at < close; ++at) {
			if (depth == 1 && is_name(at, close) && (is(at - 1, close, "(") || is(at - 1, close, ","))) {
				locals_.push_back({ token(at).text, function, last, Local::Kind::PARAMETER });
			}
			if (opens_bracket(token(at))) {
				++depth;
			} else if (closes_bracket(token(at)) && --depth == 0) {
				break;
			}
		}
		for (std::uint32_t at = function + 1; at < last; ++at) {
			const std::uint32_t end = statement(at).end;
			const std::uint32_t head = head_of(at);
			if (!is_name(head + 1, end)) {
				continue;
			}
			if (is(head, end, "for")) {
				locals_.push_back({ token(head + 1).text, at, statement(at).block_end, Local::Kind::LOOP });
			} else if (is(head, end, "var") || is(head, end, "const")) {
				const std::uint32_t equals =
						find_outside(head, end, [](const Token &here) { return here.is("=") || here.is(":="); });
				locals_.push_back({ token(head + 1).text, at, statement(statement(at).parent).block_end,
						Local::Kind::LOCAL, std::min(equals + 1, end), end });
			}
		}
	}

	/// The local that `name` is at the statement, or null.
	const Local *local(std::string_view name, std::uint32_t at) const {
		const Local *found = nullptr;
		for (const Local &known : locals_) {
			if (known.name == name && known.statement < at && at < known.block_end &&
					(found == nullptr || found->statement < known.statement)) {
				found = &known;
			}
		}
		return found;
	}

	/// The script's own variable or constant of that name, as its statement, where it has no `set` and no `get`: they
	/// would run code.
	std::uint32_t member(std::string_view name) const {
		for (std::uint32_t at = 0; at < text_.statements.size(); ++at) {
			const Statement &here = statement(at);
			if (here.parent != NO_STATEMENT || here.continuation) {
				continue;
			}
			std::uint32_t head = head_of(at);
			head += is(head, here.end, "static") ? 1U : 0U;
			if (!(is(head, here.end, "var") || is(head, here.end, "const")) || !is(head + 1, here.end, name)) {
				continue;
			}
			for (std::uint32_t word = head + 2; word < here.end; ++word) {
				if ((is(word, here.end, "set") || is(word, here.end, "get")) && !token(word - 1).is(".")) {
					return NO_STATEMENT;
				}
			}
			return here.opens_block ? NO_STATEMENT : at;
		}
		return NO_STATEMENT;
	}

	/// Whether a statement of the function gives the name, or a part of it, another value past its declaration.
	bool is_assigned(std::string_view name, std::uint32_t function) const {
		for (std::uint32_t at = function + 1; at < function_end(function); ++at) {
			if (is(head_of(at), statement(at).end, name) && assignment_in(at) < statement(at).end) {
				return true;
			}
		}
		return false;
	}

	// What stops the proof.

	void fail(std::uint32_t at) {
		if (failed_at_ == NO_STATEMENT) {
			failed_at_ = at;
		}
		failed_ = true;
	}
	void miss_type(std::uint32_t at) {
		if (untyped_at_ == NO_STATEMENT) {
			untyped_at_ = at;
		}
		untyped_ = true;
	}

	/// The type of the tokens in the statement, in the engine's words, or an empty text.
	std::string_view type_of(std::uint32_t at, std::uint32_t first, std::uint32_t end) {
		const std::uint32_t asked = types_.ask(at, first, end);
		if (asked == TypeProbe::NOT_ASKED) {
			fail(at);
			return {};
		}
		const std::string_view type = types_.type_of(asked);
		if (type.empty()) {
			miss_type(at);
		}
		return type;
	}
	std::string_view type_of(std::uint32_t at, const Expression &of) { return type_of(at, of.first, of.end); }

	/// Needs the expression to be a value: `type` where it is known already.
	void need_value(std::uint32_t at, const Expression &of) {
		if (const std::string_view type = type_of(at, of); !type.empty() && !is_value_type(type)) {
			fail(at);
		}
	}
	void need_type(std::uint32_t at, std::uint32_t first, std::uint32_t end, std::string_view wanted) {
		if (const std::string_view type = type_of(at, first, end); !type.empty() && type != wanted) {
			fail(at);
		}
	}

	// Expressions.

	/// Reads the tokens as one expression and checks it as a value.
	ExpressionTree value(std::uint32_t at, std::uint32_t first, std::uint32_t end) {
		ExpressionTree tree = ExpressionTree::of(text_.tokens, first, end);
		if (tree.is_empty()) {
			fail(at);
		} else {
			check_value(at, tree, tree.whole());
		}
		return tree;
	}

	void check_parts(std::uint32_t at, const ExpressionTree &tree, const Expression &of, std::size_t from) {
		for (std::size_t part = from; part < of.parts.size(); ++part) {
			check_value(at, tree, tree.part(of, part));
		}
	}

	/// Whether the expression is the name of a built-in type of values: `Vector3`.
	bool is_type_name(const Expression &of) const {
		return of.kind == ExpressionKind::NAME && is_value_type(token(of.mark).text);
	}

	/// Checks that to work the expression out changes nothing, and that it is a value.
	void check_value(std::uint32_t at, const ExpressionTree &tree, const Expression &of) {
		switch (of.kind) {
			case ExpressionKind::VALUE:
				return;
			case ExpressionKind::NAME:
				if (!is_one_of(CONSTANTS, token(of.mark).text)) {
					check_variable(at, token(of.mark).text);
					need_value(at, of);
				}
				return;
			case ExpressionKind::MEMBER:
				// A part of a value, or a constant of its type (`Vector3.UP`).
				if (!is_type_name(tree.part(of, 0))) {
					check_value(at, tree, tree.part(of, 0));
				}
				return;
			case ExpressionKind::INDEX:
				check_index(at, tree, of, false);
				return;
			case ExpressionKind::CALL:
				check_call(at, tree, of);
				return;
			case ExpressionKind::UNARY:
			case ExpressionKind::BINARY:
			case ExpressionKind::CHOICE:
				check_parts(at, tree, of, 0);
				return;
		}
	}

	/// Needs the name to be a local, or a variable of the script itself that runs no code.
	void check_variable(std::uint32_t at, std::string_view name) {
		if (local(name, at) != nullptr) {
			return;
		}
		if (member(name) == NO_STATEMENT) {
			fail(at);
			return;
		}
		proof_.uses_members = true;
	}

	/// Checks `array[index]` or `value[index]`, which is written where `writes`.
	void check_index(std::uint32_t at, const ExpressionTree &tree, const Expression &of, bool writes) {
		const Expression &base = tree.part(of, 0);
		const Expression &index = tree.part(of, 1);
		check_value(at, tree, index);
		if (base.kind != ExpressionKind::NAME) {
			check_value(at, tree, base);
			return;
		}
		const std::string_view name = token(base.mark).text;
		check_variable(at, name);
		const std::string_view type = type_of(at, base);
		if (is_one_of(PACKED_ARRAYS, type)) {
			uses_.push_back({ name, type, at, now_, stripe_of(at, tree, index, 0), writes, always_ });
		} else if (!type.empty() && !is_value_type(type)) {
			fail(at);
		}
	}

	void check_call(std::uint32_t at, const ExpressionTree &tree, const Expression &of) {
		const Expression &callee = tree.part(of, 0);
		check_parts(at, tree, of, 1);
		const std::string_view name = token(callee.mark).text;
		if (callee.kind == ExpressionKind::NAME) {
			// The engine looks for a type and a global function first, whatever the script declares.
			if (!is_value_type(name) && !is_one_of(PURE_FUNCTIONS, name)) {
				check_function(at, name);
				need_value(at, of);
			}
			return;
		}
		const Expression &object = tree.part(callee, 0);
		if (is_type_name(object)) {
			return;
		}
		if (object.kind == ExpressionKind::NAME) {
			if (token(object.mark).is("Time") && is_one_of(CLOCKS, name)) {
				return;
			}
			const bool measures_image = (name == "get_width" || name == "get_height") && of.parts.size() == 1;
			if (const Local *known = measures_image ? local(token(object.mark).text, at) : nullptr;
					known != nullptr && is_new_image(*known)) {
				return;
			}
			if (name == "size" || name == "is_empty") {
				check_variable(at, token(object.mark).text);
				if (const std::string_view type = type_of(at, object); !type.empty() && !is_one_of(PACKED_ARRAYS, type)) {
					fail(at);
				}
				return;
			}
		}
		// No method of these types changes the value it is called on.
		check_value(at, tree, object);
	}

	/// Checks the script's own function `name`, called at the statement: a kernel too, that writes only its own locals.
	void check_function(std::uint32_t at, std::string_view name) {
		const std::uint32_t function = function_named(name);
		if (function == NO_STATEMENT || function == function_ || calls_.size() == MOST_LINKS ||
				std::find(calls_.begin(), calls_.end(), function) != calls_.end()) {
			fail(at);
			return;
		}
		if (!is(function_name(function) - 2, statement(function).end, "static") || function_name(function) < 2) {
			proof_.calls_replaceable = true;
		}
		if (!checked_.insert(function).second) {
			return;
		}
		read_locals(function);
		if (holds_unread(function) || has_worked_default(function)) {
			fail(function);
			return;
		}
		calls_.push_back(function);
		const std::uint32_t before = std::exchange(now_, function);
		const bool always = std::exchange(always_, false);
		check_block(function + 1, function_end(function));
		always_ = always;
		now_ = before;
		calls_.pop_back();
	}

	// Which element an index is.

	std::optional<std::int64_t> whole_number(std::uint32_t at) const {
		const std::string_view text = token(at).text;
		std::int64_t number = 0;
		const auto [past, error] = std::from_chars(text.data(), text.data() + text.size(), number);
		const bool read = token(at).kind == TokenKind::NUMBER && error == std::errc() && past == text.data() + text.size();
		return read && number <= MOST_INDEX ? std::optional(number) : std::nullopt;
	}

	std::optional<Stripe> stripe_of(std::uint32_t at, std::uint32_t first, std::uint32_t end, std::size_t links) const {
		const ExpressionTree tree = ExpressionTree::of(text_.tokens, first, end);
		return tree.is_empty() ? std::nullopt : stripe_of(at, tree, tree.whole(), links);
	}

	std::optional<Stripe> stripe_of(std::uint32_t at, const ExpressionTree &tree, const Expression &of,
			std::size_t links) const {
		if (now_ != function_ || links > MOST_LINKS) {
			return std::nullopt;
		}
		if (of.kind == ExpressionKind::VALUE) {
			const std::optional<std::int64_t> number = whole_number(of.mark);
			return number.has_value() ? std::optional(Stripe{ 0, *number, *number }) : std::nullopt;
		}
		if (of.kind == ExpressionKind::NAME) {
			return stripe_of_name(at, token(of.mark).text, links);
		}
		if (of.kind != ExpressionKind::BINARY) {
			return std::nullopt;
		}
		const std::optional<Stripe> left = stripe_of(at, tree, tree.part(of, 0), links + 1);
		const std::optional<Stripe> right = stripe_of(at, tree, tree.part(of, 1), links + 1);
		if (!left.has_value() || !right.has_value()) {
			return std::nullopt;
		}
		Stripe made;
		if (token(of.mark).is("+")) {
			made = { left->times + right->times, left->from + right->from, left->to + right->to };
		} else if (token(of.mark).is("*")) {
			const bool by_right = right->times == 0 && right->from == right->to;
			if (!by_right && !(left->times == 0 && left->from == left->to)) {
				return std::nullopt;
			}
			const Stripe &what = by_right ? *left : *right;
			const std::int64_t by = by_right ? right->from : left->from;
			made = { what.times * by, what.from * by, what.to * by };
		} else {
			return std::nullopt;
		}
		return made.times <= MOST_INDEX && made.to <= MOST_INDEX ? std::optional(made) : std::nullopt;
	}

	std::optional<Stripe> stripe_of_name(std::uint32_t at, std::string_view name, std::size_t links) const {
		if (const Local *known = local(name, at)) {
			if (known->kind == Local::Kind::LOOP && known->statement == loop_) {
				return Stripe{ 1, 0, 0 };
			}
			if (known->kind == Local::Kind::LOOP) {
				// Another loop's, which counts up to a number that the script writes.
				const std::uint32_t head = head_of(known->statement);
				const std::uint32_t end = statement(known->statement).end - 1;
				const std::uint32_t in = find_outside(head, end, [](const Token &here) { return here.is("in"); });
				const std::optional<Stripe> count = stripe_of(known->statement, in + 1, end, links + 1);
				const bool fixed = count.has_value() && count->times == 0 && count->from == count->to && count->to > 0;
				return fixed ? std::optional(Stripe{ 0, 0, count->to - 1 }) : std::nullopt;
			}
			const bool fixed = known->kind == Local::Kind::LOCAL && known->first < known->end && !is_assigned(name, function_);
			return fixed ? stripe_of(known->statement, known->first, known->end, links + 1) : std::nullopt;
		}
		const std::uint32_t declared = member(name);
		if (declared == NO_STATEMENT || !is(head_of(declared), statement(declared).end, "const")) {
			return std::nullopt;
		}
		const std::uint32_t end = statement(declared).end;
		const std::uint32_t equals = find_outside(head_of(declared), end,
				[](const Token &here) { return here.is("=") || here.is(":="); });
		return equals < end ? stripe_of(declared, equals + 1, end, links + 1) : std::nullopt;
	}

	// Statements of the loop, and of the functions that it calls.

	void check_block(std::uint32_t first, std::uint32_t end) {
		for (std::uint32_t at = first; at < end;) {
			at = check_statement(at);
		}
	}

	/// Checks the statement with its block, and gives the one past it.
	std::uint32_t check_statement(std::uint32_t at) {
		const Statement &here = statement(at);
		const std::uint32_t head = head_of(at);
		const std::uint32_t last = here.opens_block ? here.end - 1 : here.end;
		const auto word = [&](std::string_view text) {
			return head < here.end && token(head).kind == TokenKind::KEYWORD && token(head).is(text);
		};
		if (here.continuation) {
			fail(at);
		} else if (word("if") || word("elif") || word("else") || word("while")) {
			if (!word("else")) {
				value(at, head + 1, last);
			}
			const bool always = std::exchange(always_, false);
			loops_ += word("while") ? 1 : 0;
			check_block(at + 1, here.block_end);
			loops_ -= word("while") ? 1 : 0;
			always_ = always;
			return here.block_end;
		} else if (word("for")) {
			check_count(at);
			++loops_;
			check_block(at + 1, here.block_end);
			--loops_;
			return here.block_end;
		} else if (word("var") || word("const")) {
			check_declaration(at);
		} else if (word("break") || word("continue")) {
			// Out of the outermost loop, the turns after it hang on this one. The rest of this turn is left out by
			// both.
			skips_ = true;
			if (word("break") && loops_ == 0) {
				fail(at);
			}
		} else if (word("return")) {
			if (now_ == function_) {
				fail(at);
			} else if (head + 1 < here.end) {
				value(at, head + 1, here.end);
			}
		} else if (!word("pass") && !is_scope_call(head, here.end)) {
			check_assignment(at);
		}
		if (here.block_end > at + 1) {
			fail(at);
		}
		return here.block_end;
	}

	/// A call of the cost scope itself, whose arguments call nothing but `size`.
	bool is_scope_call(std::uint32_t head, std::uint32_t end) const {
		if (!is(head, end, SCOPE_CLASS) || !is(head + 1, end, ".") || !is(head + 3, end, "(") || !is(end - 1, end, ")")) {
			return false;
		}
		for (std::uint32_t at = head + 4; at < end; ++at) {
			if (is(at, end, "(") && !is(at - 1, end, "size")) {
				return false;
			}
		}
		return true;
	}

	void check_declaration(std::uint32_t at) {
		const std::uint32_t end = statement(at).end;
		const std::uint32_t equals =
				find_outside(head_of(at), end, [](const Token &here) { return here.is("=") || here.is(":="); });
		if (equals < end) {
			value(at, equals + 1, end);
		}
	}

	/// Checks what a `for` runs over: a count, `range` of it, or a loop whose first number may be less than 0.
	void check_count(std::uint32_t at) {
		const std::uint32_t head = head_of(at);
		const std::uint32_t end = statement(at).end - (statement(at).opens_block ? 1U : 0U);
		const std::uint32_t in = find_outside(head, end, [](const Token &here) { return here.is("in"); });
		const ExpressionTree tree = ExpressionTree::of(text_.tokens, std::min(in + 1, end), end);
		if (tree.is_empty()) {
			fail(at);
			return;
		}
		const Expression &over = tree.whole();
		const bool range = over.kind == ExpressionKind::CALL && tree.part(over, 0).kind == ExpressionKind::NAME &&
				token(tree.part(over, 0).mark).is("range");
		if (!range) {
			check_value(at, tree, over);
			need_type(at, over.first, over.end, INTEGER);
			return;
		}
		check_parts(at, tree, over, 1);
		// An element counted from the end is another turn's: a turn below 0 has it.
		if (at == loop_ && over.parts.size() > 2) {
			const Expression &from = tree.part(over, 1);
			const bool counts_up = from.kind == ExpressionKind::VALUE && whole_number(from.mark).has_value() &&
					(over.parts.size() == 3 ||
							(tree.part(over, 3).kind == ExpressionKind::VALUE && whole_number(tree.part(over, 3).mark).has_value()));
			if (!counts_up) {
				fail(at);
			}
		}
	}

	/// Checks `local = value`, `local.x += value` and `array[index] = value`.
	void check_assignment(std::uint32_t at) {
		const Statement &here = statement(at);
		const std::uint32_t equals = assignment_in(at);
		if (equals == here.end) {
			check_drawn_pixel(at);
			return;
		}
		value(at, equals + 1, here.end);
		const ExpressionTree tree = ExpressionTree::of(text_.tokens, here.first, equals);
		if (tree.is_empty()) {
			fail(at);
			return;
		}
		// Down to what is written: a part of a value is in the value.
		const Expression *to = &tree.whole();
		while (to->kind == ExpressionKind::MEMBER ||
				(to->kind == ExpressionKind::INDEX && tree.part(*to, 0).kind != ExpressionKind::NAME)) {
			if (to->kind == ExpressionKind::INDEX) {
				check_value(at, tree, tree.part(*to, 1));
			}
			to = &tree.part(*to, 0);
			// An object's own variable is no part of a value.
			need_value(at, *to);
		}
		const Expression &base = to->kind == ExpressionKind::INDEX ? tree.part(*to, 0) : *to;
		if (base.kind != ExpressionKind::NAME) {
			fail(at);
			return;
		}
		const std::string_view name = token(base.mark).text;
		const std::size_t uses = uses_.size();
		if (to->kind == ExpressionKind::INDEX) {
			check_index(at, tree, *to, true);
			// A part of an element, and an operator, keep some of what was there.
			replaces_ = replaces_ && token(equals).is("=") && to == &tree.whole();
			if (uses_.size() > uses) {
				return;
			}
		} else {
			need_value(at, base);
		}
		// Not an array, so it must be a local of this turn, or of the function that the turn calls.
		const Local *known = local(name, at);
		const bool own = known != nullptr && known->kind != Local::Kind::LOOP &&
				(now_ != function_ || (loop_ != NO_STATEMENT && known->statement > loop_));
		if (!own && !(to->kind == ExpressionKind::INDEX && type_of(at, base).empty())) {
			fail(at);
		}
	}

	// What is outside the loop.

	/// Checks a statement of the path that is outside its loop, and gives the one to go on with.
	std::uint32_t outer_statement(std::uint32_t at) {
		const Statement &here = statement(at);
		const std::uint32_t head = head_of(at);
		if (here.continuation || head >= here.end) {
			fail(at);
			return at + 1;
		}
		if (is(head, here.end, "for") && loop_ == NO_STATEMENT) {
			loop_ = at;
			always_ = true;
			check_count(at);
			check_block(at + 1, here.block_end);
			always_ = false;
			return here.block_end;
		}
		if (is(head, here.end, "if") || is(head, here.end, "elif")) {
			value(at, head + 1, here.opens_block ? here.end - 1 : here.end);
		} else if (is(head, here.end, "var")) {
			if (!makes_storage(at)) {
				check_declaration(at);
			}
		} else if (const Sink sink = sink_of(at); sink.kind == Sink::Kind::UNTYPED) {
			miss_type(at);
		} else if (sink.kind == Sink::Kind::NONE && !is(head, here.end, "else") && !is(head, here.end, "pass") &&
				!is(head, here.end, "return") && !is_scope_call(head, here.end) && !fits_array(at)) {
			// A local that only this function knows.
			const std::uint32_t equals = assignment_in(at);
			if (equals < here.end && equals == head + 1 && local(token(head).text, at) != nullptr) {
				value(at, equals + 1, here.end);
				need_type_of_value(at, head);
			} else if (keeps_array(at, equals)) {
				proof_.uses_members = true;
			} else {
				fail(at);
			}
		}
		return at + 1;
	}

	/// Whether the statement, after the loop, only puts an array that this function makes into a variable of the script
	/// that has no setter: `_places = out`.
	bool keeps_array(std::uint32_t at, std::uint32_t equals) const {
		const Statement &here = statement(at);
		const std::uint32_t head = head_of(at);
		if (loop_ == NO_STATEMENT || at < statement(loop_).block_end || equals != head + 1 || !is(equals, here.end, "=") ||
				here.end != equals + 2 || !is_name(head, here.end) || !is_name(equals + 1, here.end)) {
			return false;
		}
		const std::uint32_t kept = member(token(head).text);
		const Local *made = local(token(equals + 1).text, at);
		return kept != NO_STATEMENT && made != nullptr && is_new_array(*made);
	}

	void need_type_of_value(std::uint32_t at, std::uint32_t name) {
		if (const std::string_view type = type_of(at, name, name + 1); !type.empty() && !is_value_type(type)) {
			fail(at);
		}
	}

	/// Whether the statement declares a new, empty packed array, or an image that this function makes.
	bool makes_storage(std::uint32_t at) const {
		const Local *made = declared_at(at);
		return made != nullptr && (is_new_array(*made) || is_new_image(*made));
	}
	const Local *declared_at(std::uint32_t at) const {
		const auto found = std::find_if(locals_.begin(), locals_.end(),
				[at](const Local &known) { return known.statement == at && known.kind == Local::Kind::LOCAL; });
		return found != locals_.end() ? &*found : nullptr;
	}
	bool is_new_array(const Local &made) const {
		if (made.kind != Local::Kind::LOCAL) {
			return false;
		}
		if (made.first == made.end) {
			return is(made.end - 2, made.end, ":") && is_one_of(PACKED_ARRAYS, token(made.end - 1).text);
		}
		return made.end == made.first + 3 && is_one_of(PACKED_ARRAYS, token(made.first).text) && is(made.first + 1, made.end, "(");
	}
	bool is_new_image(const Local &made) const {
		if (made.kind != Local::Kind::LOCAL || !is(made.first, made.end, "Image") || !is(made.first + 1, made.end, ".") ||
				!(is(made.first + 2, made.end, "create") || is(made.first + 2, made.end, "create_empty")) ||
				!is(made.first + 3, made.end, "(") || !is(made.end - 1, made.end, ")")) {
			return false;
		}
		// Its arguments call nothing.
		return std::none_of(text_.tokens.begin() + made.first + 4, text_.tokens.begin() + made.end,
				[](const Token &here) { return here.is("("); });
	}

	/// `out.resize(count)` and `out.fill(value)`, of an array that this function makes.
	bool fits_array(std::uint32_t at) {
		const std::uint32_t head = head_of(at);
		const std::uint32_t end = statement(at).end;
		if (!is_name(head, end) || !is(head + 1, end, ".") || !(is(head + 2, end, "resize") || is(head + 2, end, "fill")) ||
				!is(head + 3, end, "(")) {
			return false;
		}
		const Local *made = local(token(head).text, at);
		if (made == nullptr || !is_new_array(*made)) {
			return false;
		}
		value(at, head + 4, end - 1);
		return true;
	}

	/// What a statement gives to the drawing, by its name.
	struct Sink {
		enum class Kind : std::uint8_t {
			NONE,
			/// It is written as one, but the type of what takes it is not known.
			UNTYPED,
			DRAWN,
		} kind = Kind::NONE;
		std::string_view given;
		/// The token that names it.
		std::uint32_t at = NOT_FOUND;
	};

	/// Whether the statement gives an array or an image to the drawing, and to nothing else: `multimesh.buffer = out`,
	/// `RenderingServer.multimesh_set_buffer(rid, out)`, `texture.update(image)`.
	Sink sink_of(std::uint32_t at) {
		const std::uint32_t head = head_of(at);
		const std::uint32_t end = statement(at).end;
		std::uint32_t what = NOT_FOUND;
		std::uint32_t object_end = head;
		std::string_view object_type;
		if (end >= head + 5 && is(end - 2, end, "=") && is(end - 3, end, "buffer") && is(end - 4, end, ".")) {
			what = end - 1;
			object_end = end - 4;
			object_type = "MultiMesh";
		} else if (end >= head + 6 && is(end - 1, end, ")") && is(end - 3, end, "(") && is(end - 4, end, "update") &&
				is(end - 5, end, ".")) {
			what = end - 2;
			object_end = end - 5;
			object_type = "ImageTexture";
		} else if (end >= head + 8 && is(head, end, "RenderingServer") && is(head + 2, end, "multimesh_set_buffer") &&
				is(end - 3, end, ",") && is(end - 1, end, ")")) {
			what = end - 2;
		}
		if (what == NOT_FOUND || !is_name(what, end)) {
			return {};
		}
		if (!object_type.empty()) {
			// A name, or a path of names: nothing that a call could do.
			for (std::uint32_t word = head; word < object_end; ++word) {
				if (!is_name(word, end) && !is(word, end, ".")) {
					return {};
				}
			}
			const std::string_view type = types_.type_of(types_.ask(at, head, object_end));
			if (type != object_type) {
				return { type.empty() ? Sink::Kind::UNTYPED : Sink::Kind::NONE, {}, NOT_FOUND };
			}
		}
		return { Sink::Kind::DRAWN, token(what).text, what };
	}

	// What is only drawn.

	/// What the function does with a local array or image that it makes itself.
	struct Fate {
		/// Whether nothing but this function can have it, besides the drawing.
		bool own = false;
		/// Whether the function itself uses what the loop makes nowhere else: it reads and changes nothing of it after.
		bool only_drawn = true;
		std::uint32_t sinks = 0;
	};

	Fate fate_of(std::string_view name) {
		Fate fate;
		const Local *made = nullptr;
		for (const Local &known : locals_) {
			if (known.name == name && known.statement >= function_ && known.statement < function_end(function_)) {
				if (made != nullptr) {
					return fate;
				}
				made = &known;
			}
		}
		if (made == nullptr || !(is_new_array(*made) || is_new_image(*made))) {
			return fate;
		}
		const bool image = is_new_image(*made);
		// Where both are in one block, what is written before the loop runs before it. Else a loop around it can run it after.
		const bool straight = loop_ != NO_STATEMENT && statement(loop_).parent == statement(made->statement).parent;
		for (std::uint32_t at = made->statement + 1; at < function_end(function_); ++at) {
			const Statement &here = statement(at);
			const Sink sink = sink_of(at);
			// What is given before the loop is not what the loop makes.
			const bool past = loop_ != NO_STATEMENT && at >= statement(loop_).block_end;
			const bool drawn = sink.kind == Sink::Kind::DRAWN && sink.given == name && past;
			const bool in_loop = loop_ != NO_STATEMENT && at >= loop_ && !past;
			for (std::uint32_t word = here.first; word < here.end; ++word) {
				if (!is(word, here.end, name) || (word > here.first && token(word - 1).is("."))) {
					continue;
				}
				const std::string_view call = is(word + 1, here.end, ".") && word + 2 < here.end ? token(word + 2).text :
																								  std::string_view();
				const bool known = image ? call == "set_pixel" || call == "get_width" || call == "get_height" :
										   is(word + 1, here.end, "[") || call == "size" || call == "resize" || call == "fill" ||
								call == "is_empty";
				const bool measures = call == "size" || call == "is_empty" || call == "get_width" || call == "get_height";
				if (drawn && word == sink.at) {
					++fate.sinks;
				} else if (!known) {
					return fate;
				} else if (!measures && !in_loop && (past || (!straight && call != "resize"))) {
					fate.only_drawn = false;
				}
			}
		}
		fate.own = true;
		return fate;
	}

	/// `image.set_pixel(x, y, color)`: the one call that a loop's statement may be.
	void check_drawn_pixel(std::uint32_t at) {
		const Statement &here = statement(at);
		const std::uint32_t head = head_of(at);
		const ExpressionTree tree = ExpressionTree::of(text_.tokens, head, here.end);
		if (now_ != function_ || tree.is_empty() || tree.whole().kind != ExpressionKind::CALL || tree.whole().parts.size() != 4) {
			fail(at);
			return;
		}
		const Expression &callee = tree.part(tree.whole(), 0);
		if (callee.kind != ExpressionKind::MEMBER || !token(callee.mark).is("set_pixel") ||
				tree.part(callee, 0).kind != ExpressionKind::NAME) {
			fail(at);
			return;
		}
		check_parts(at, tree, tree.whole(), 1);
		++pixels_;
		pixel_ = { token(head).text, at, name_of(tree.part(tree.whole(), 1)), name_of(tree.part(tree.whole(), 2)), always_ };
	}
	std::string_view name_of(const Expression &of) const {
		return of.kind == ExpressionKind::NAME ? token(of.mark).text : std::string_view();
	}

	/// Whether the loop of `variable`, at the pixel's statement, runs over the whole of the image's `side`: 0 for its
	/// width, 1 for its height.
	bool covers(std::string_view variable, const Local &image, std::uint32_t side) const {
		const Local *known = local(variable, pixel_.statement);
		if (known == nullptr || known->kind != Local::Kind::LOOP) {
			return false;
		}
		const std::uint32_t end = statement(known->statement).end - 1;
		const std::uint32_t from =
				find_outside(head_of(known->statement), end, [](const Token &here) { return here.is("in"); }) + 1;
		if (end == from + 5 && is(from, end, image.name) && is(from + 2, end, side == 0 ? "get_width" : "get_height")) {
			return true;
		}
		// Else the words that the image was made with, which must still mean the same.
		std::uint32_t first = image.first + 4;
		for (std::uint32_t before = 0; before < side; ++before) {
			first = find_outside(first, image.end - 1, [](const Token &here) { return here.is(","); }) + 1;
		}
		const std::uint32_t past = find_outside(first, image.end - 1, [](const Token &here) { return here.is(","); });
		if (past - first != end - from || past == first) {
			return false;
		}
		for (std::uint32_t word = 0; word < past - first; ++word) {
			const Token &made = token(first + word);
			const bool plain = made.kind == TokenKind::NUMBER || made.kind == TokenKind::NAME || made.kind == TokenKind::OPERATOR;
			if (!plain || made.is("(") || !token(from + word).is(made.text) ||
					(made.kind == TokenKind::NAME && is_assigned(made.text, function_))) {
				return false;
			}
		}
		return true;
	}

	bool is_fragment() {
		if (pixels_ != 1 || !pixel_.always || skips_ || !uses_.empty() || pixel_.x == pixel_.y) {
			return false;
		}
		const Fate fate = fate_of(pixel_.image);
		const Local *image = local(pixel_.image, pixel_.statement);
		if (!fate.own || !fate.only_drawn || fate.sinks != 1 || image == nullptr || !is_new_image(*image)) {
			return false;
		}
		// The two loops, and no other around it.
		const std::uint32_t inner = statement(pixel_.statement).parent;
		return statement(inner).parent == loop_ && covers(pixel_.x, *image, 0) && covers(pixel_.y, *image, 1);
	}

	// The proof.

	/// Whether each turn keeps to its own elements of every array that may be one that the loop writes.
	bool are_turns_apart() {
		std::map<std::string_view, bool> own;
		const auto is_own = [&](std::string_view name) {
			const auto [found, added] = own.try_emplace(name, false);
			if (added) {
				found->second = fate_of(name).own;
			}
			return found->second;
		};
		for (const ElementUse &write : uses_) {
			if (!write.writes) {
				continue;
			}
			if (write.function != function_ || !write.stripe.has_value() || !write.stripe->is_own()) {
				shared_at_ = write.statement;
				return false;
			}
			for (const ElementUse &other : uses_) {
				const bool same_name = other.function == function_ && other.array == write.array;
				const bool may_be_same =
						same_name || (other.type == write.type && !is_own(write.array) && !(other.function == function_ && is_own(other.array)));
				if (may_be_same && (!other.stripe.has_value() || !other.stripe->is_own() || other.stripe->times != write.stripe->times)) {
					shared_at_ = other.statement;
					return false;
				}
			}
		}
		return true;
	}

	KernelProof finish() {
		const auto put = [this](Kernel kernel, bool holds) { proof_.holds[static_cast<std::size_t>(kernel)] = holds; };
		std::set<std::string_view> written;
		bool only_writes = true;
		bool always = true;
		for (const ElementUse &use : uses_) {
			if (use.writes) {
				written.insert(use.array);
				always = always && use.always;
			} else {
				only_writes = false;
			}
		}
		bool drawn = !written.empty();
		for (const std::string_view array : written) {
			const Fate fate = fate_of(array);
			drawn = drawn && fate.own && fate.only_drawn && fate.sinks == 1;
		}
		const bool fragment = is_fragment();
		if (!failed_ && !untyped_) {
			const bool worker = !written.empty() && pixels_ == 0 && are_turns_apart();
			const bool compute = worker && drawn;
			put(Kernel::WORKER, worker);
			put(Kernel::COMPUTE, compute);
			put(Kernel::VERTEX, compute && only_writes && always && replaces_ && !skips_);
			put(Kernel::FRAGMENT, fragment && written.empty());
		}
		proof_.lacks_types = untyped_ && !failed_;
		// The turns are compared only once nothing else stops the proof.
		const std::uint32_t stops_at = failed_ ? failed_at_ : untyped_ ? untyped_at_ : shared_at_;
		proof_.line = stops_at >= text_.statements.size() ? 0 : statement(stops_at).line;
		return proof_;
	}

	/// The one `set_pixel` of the loop.
	struct Pixel {
		std::string_view image;
		std::uint32_t statement = 0;
		std::string_view x;
		std::string_view y;
		bool always = false;
	};

	const ScriptText &text_;
	TypeProbe &types_;
	KernelProof proof_;
	std::uint32_t first_ = 0;
	std::uint32_t end_ = 0;
	/// The function of the path, and the one that is being checked.
	std::uint32_t function_ = 0;
	std::uint32_t now_ = 0;
	/// The outermost loop, once it is reached, and how many loops in it are open.
	std::uint32_t loop_ = NO_STATEMENT;
	std::uint32_t loops_ = 0;
	std::vector<Local> locals_;
	std::set<std::uint32_t> read_;
	std::set<std::uint32_t> checked_;
	std::vector<std::uint32_t> calls_;
	std::vector<ElementUse> uses_;
	Pixel pixel_;
	std::uint32_t pixels_ = 0;
	/// Whether each turn runs what is being checked.
	bool always_ = false;
	/// Whether something leaves out a part of a turn.
	bool skips_ = false;
	/// Whether each write to an element gives it a whole new value.
	bool replaces_ = true;
	/// The first statement that stops the proof, that has a type nobody told, and that uses another turn's element.
	std::uint32_t failed_at_ = NO_STATEMENT;
	std::uint32_t untyped_at_ = NO_STATEMENT;
	std::uint32_t shared_at_ = NO_STATEMENT;
	bool failed_ = false;
	bool untyped_ = false;
};

} // namespace

KernelProof check_kernel(const ScriptText &text, LineRange lines, TypeProbe &types) {
	return KernelChecker(text, types).check(lines);
}

} // namespace gubbins::advisor
