#include "modules/guide/clause_text.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <godot_cpp/variant/packed_string_array.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/figures/figure_text.h"
#include "core/gubbins_host.h"
#include "core/text.h"
#include "core/logic/trigger_compiler.h"
#include "modules/guide/guidance_text.h"

namespace gubbins {

namespace {

using trigger::OpCode;

constexpr double USEC_A_SECOND = 1'000'000.0;
/// The decimal places of a number in a clause that no figure gives a unit.
constexpr int PRECISION = 2;

/// Takes each id as a metric, for a clause that is only read.
class Names : public trigger::MetricResolver {
public:
	std::optional<std::uint32_t> resolve(std::string_view id) override {
		ids.push_back(string_of(id));
		return static_cast<std::uint32_t>(ids.size() - 1);
	}

	std::vector<godot::String> ids;
};

/// What a step of the clause leaves: a value, one condition, or several of which all or any must be true.
struct Item {
	enum class Kind : std::uint8_t { VALUE, CONDITION, ALL, ANY };
	/// How closely the parts of a value belong together: a value goes in brackets inside a closer one.
	enum class Binding : std::uint8_t { SUM, PRODUCT, WHOLE };

	Kind kind = Kind::VALUE;
	Binding binding = Binding::WHOLE;
	/// A value in words.
	godot::String text;
	/// A value's figure, or its slope, as `figure_value` knows it; empty for a value that was worked out.
	godot::String expression;
	/// A value that is known now: a number, or a budget and a share of it.
	std::optional<double> number;
	/// What `number` is a share of, in words, where it is one of a figure; and which share.
	godot::String whole;
	/// The budget that `whole` names, or empty.
	godot::StringName budget;
	double share = 1.0;
	/// The two values whose difference this is.
	godot::String minuend;
	godot::String subtrahend;
	logic::ValueUnit unit = logic::ValueUnit::NONE;
	/// The conditions, each a line.
	godot::PackedStringArray lines;
};

godot::String seconds_text(double seconds) {
	return measured_text(seconds, logic::ValueUnit::NONE, PRECISION) + " s";
}

/// Reads one clause, step by step.
class Reader {
public:
	explicit Reader(const GubbinsHost &host) : host_(host) {}

	/// The clause as one item, or nothing where it does not compile.
	std::optional<Item> read(const godot::String &clause) {
		const std::string text = utf8_of(clause);
		trigger::CompileError error;
		if (!trigger::compile(text, trigger::ExpressionKind::TRIGGER, names_, program_, error)) {
			return std::nullopt;
		}
		for (const trigger::Op &op : program_.ops) {
			step(op);
		}
		return as_condition(pop());
	}

	double seconds() const { return static_cast<double>(program_.sustain_usec) / USEC_A_SECOND; }

private:
	Item pop() {
		Item item = std::move(stack_.back());
		stack_.pop_back();
		return item;
	}

	void step(const trigger::Op &op) {
		switch (op.code) {
			case OpCode::CONSTANT:
				stack_.push_back(constant(program_.constants[op.operand]));
				return;
			case OpCode::METRIC:
				stack_.push_back(metric(names_.ids[op.operand]));
				return;
			case OpCode::SLOPE:
				stack_.push_back(slope(pop(), static_cast<double>(program_.slope_windows_usec[op.operand]) / USEC_A_SECOND));
				return;
			case OpCode::NEGATE: {
				const Item item = pop();
				stack_.push_back(is_plain(item) ? constant(-*item.number) : worked_out(item, "-" + operand(item, Item::Binding::WHOLE)));
				return;
			}
			case OpCode::CHANGED: {
				stack_.push_back(condition(host_.translate_filled("{value} changed", { { "value", operand(pop()) } })));
				return;
			}
			case OpCode::NOT: {
				const Item item = as_condition(pop());
				stack_.push_back(condition(host_.translate_filled("not ({condition})", { { "condition", on_one_line(item) } })));
				return;
			}
			default:
				break;
		}
		const Item second = pop();
		const Item first = pop();
		stack_.push_back(pair(op.code, first, second));
	}

	Item pair(OpCode code, const Item &first, const Item &second) {
		switch (code) {
			case OpCode::AND:
				return joined(as_condition(first), as_condition(second), Item::Kind::ALL);
			case OpCode::OR:
				return joined(as_condition(first), as_condition(second), Item::Kind::ANY);
			case OpCode::MULTIPLY:
				if (is_plain(first) && !is_plain(second)) {
					return share_of(second, *first.number);
				}
				if (is_plain(second)) {
					return share_of(first, *second.number);
				}
				return infix(first, " × ", second, Item::Binding::PRODUCT);
			case OpCode::DIVIDE:
				if (is_plain(second) && *second.number != 0.0) {
					return share_of(first, 1.0 / *second.number);
				}
				return infix(first, " / ", second, Item::Binding::PRODUCT);
			case OpCode::ADD:
				return infix(first, " + ", second, Item::Binding::SUM);
			case OpCode::SUBTRACT: {
				Item item = infix(first, " - ", second, Item::Binding::SUM);
				item.minuend = operand(first);
				item.subtrahend = operand(second);
				return item;
			}
			case OpCode::MAX:
				if (!first.minuend.is_empty() && first.minuend == second.subtrahend && first.subtrahend == second.minuend) {
					return worked_out(first, host_.translate_filled("Difference between {first} and {second}",
													 { { "first", first.minuend }, { "second", first.subtrahend } }));
				}
				return worked_out(first, host_.translate_filled("the greater of {first} and {second}",
												 { { "first", operand(first) }, { "second", operand(second) } }));
			case OpCode::MIN:
				return worked_out(first, host_.translate_filled("the lesser of {first} and {second}",
												 { { "first", operand(first) }, { "second", operand(second) } }));
			default:
				return compared(code, first, second);
		}
	}

	/// Whether `item` is a number of the clause itself.
	static bool is_plain(const Item &item) { return item.number.has_value() && item.whole.is_empty(); }

	static Item constant(double number) {
		Item item;
		item.number = number;
		return item;
	}

	static Item condition(const godot::String &line) {
		Item item;
		item.kind = Item::Kind::CONDITION;
		item.lines.push_back(line);
		return item;
	}

	Item metric(const godot::String &id) const {
		Item item;
		item.expression = id;
		item.text = figure_name(id, host_);
		const std::optional<Figure> figure = resolve_figure(utf8_of(id), host_);
		if (figure.has_value()) {
			item.unit = figure->unit;
			if (figure->source == FigureSource::BUDGET) {
				item.whole = item.text;
				item.budget = godot::StringName(id.trim_prefix("budget."));
				if (std::isfinite(figure->constant)) {
					item.number = figure->constant;
				}
			}
		}
		return item;
	}

	Item slope(const Item &of, double seconds) const {
		const godot::String window = measured_text(seconds, logic::ValueUnit::NONE, PRECISION) + "s";
		Item item;
		item.unit = of.unit;
		if (!of.expression.is_empty() && of.share == 1.0) {
			// In quotes, as an id may hold any character but its own quote.
			const godot::String quote = of.expression.contains("'") ? "\"" : "'";
			item.expression = "slope(" + quote + of.expression + quote + ", " + window + ")";
			item.text = figure_name(item.expression, host_);
		} else {
			item.text = host_.translate_filled("{figure}, change over {window}",
					{ { "figure", operand(of, Item::Binding::WHOLE) }, { "window", seconds_text(seconds) } });
		}
		return item;
	}

	/// `factor` times `item`.
	Item share_of(const Item &item, double factor) const {
		if (is_plain(item)) {
			return constant(*item.number * factor);
		}
		Item share = item;
		share.whole = item.whole.is_empty() ? operand(item, Item::Binding::WHOLE) : item.whole;
		share.kind = Item::Kind::VALUE;
		share.binding = Item::Binding::WHOLE;
		share.share = item.share * factor;
		if (share.number.has_value()) {
			share.number = *share.number * factor;
		}
		share.text = share_text(share, share.whole);
		return share;
	}

	godot::String share_text(const Item &item, const godot::String &whole) const {
		return item.share == 1.0 ?
				whole :
				host_.translate_filled("{share} of {figure}",
						{ { "share", measured_text(item.share * 100.0, logic::ValueUnit::NONE, PRECISION) + " %" },
								{ "figure", whole } });
	}

	/// A value inside a longer one, in brackets where its parts belong together less closely than `least`.
	godot::String operand(const Item &item, Item::Binding least = Item::Binding::SUM) const {
		if (is_plain(item)) {
			return measured_text(*item.number, logic::ValueUnit::COUNT, 0);
		}
		if (item.kind != Item::Kind::VALUE) {
			return "(" + on_one_line(item) + ")";
		}
		return item.binding < least ? "(" + item.text + ")" : item.text;
	}

	/// A value worked out from `source`, whose unit it has.
	static Item worked_out(const Item &source, const godot::String &text) {
		Item item;
		item.unit = source.unit;
		item.text = text;
		return item;
	}

	Item infix(const Item &first, const char *sign, const Item &second, Item::Binding binding) const {
		// The second one also where it is as close: a - (b - c).
		const Item::Binding closer = binding == Item::Binding::SUM ? Item::Binding::PRODUCT : Item::Binding::WHOLE;
		Item item = worked_out(is_plain(first) ? second : first,
				godot::String::utf8(sign).join({ operand(first, binding), operand(second, closer) }));
		item.binding = binding;
		return item;
	}

	/// `limit` as a value of `figure` is compared with it, in the unit of `figure`.
	godot::String amount(const Item &figure, const Item &limit) const {
		if (!limit.number.has_value()) {
			return operand(limit);
		}
		const godot::String number = figure.expression.is_empty() || figure.share != 1.0 ?
				measured_text(*limit.number, figure.unit, PRECISION) :
				figure_value(figure.expression, *limit.number, host_);
		if (limit.whole.is_empty()) {
			return number;
		}
		const std::optional<Figure> own = resolve_figure(utf8_of(figure.expression), host_);
		const bool is_own = own.has_value() && !limit.budget.is_empty() && own->budget == limit.budget;
		return host_.translate_filled("{amount} ({share})",
				{ { "amount", number }, { "share", share_text(limit, is_own ? host_.translate("its budget") : limit.whole) } });
	}

	Item compared(OpCode code, const Item &first, const Item &second) const {
		if (first.number.has_value() && !second.number.has_value()) {
			return compared(mirrored(code), second, first);
		}
		const godot::String limit = amount(first, second);
		godot::String text = limit;
		switch (code) {
			case OpCode::LESS:
				text = host_.translate_filled("less than {amount}", { { "amount", limit } });
				break;
			case OpCode::LESS_EQUAL:
				text = host_.translate_filled("at most {amount}", { { "amount", limit } });
				break;
			case OpCode::GREATER:
				text = host_.translate_filled("more than {amount}", { { "amount", limit } });
				break;
			case OpCode::GREATER_EQUAL:
				text = host_.translate_filled("at least {amount}", { { "amount", limit } });
				break;
			case OpCode::NOT_EQUAL:
				text = host_.translate_filled("not {amount}", { { "amount", limit } });
				break;
			default:
				break;
		}
		return line_of(first, text);
	}

	Item line_of(const Item &value, const godot::String &text) const {
		return condition(godot::String(": ").join({ operand(value), text }));
	}

	/// The comparison that says the same with its two sides exchanged.
	static OpCode mirrored(OpCode code) {
		switch (code) {
			case OpCode::LESS:
				return OpCode::GREATER;
			case OpCode::LESS_EQUAL:
				return OpCode::GREATER_EQUAL;
			case OpCode::GREATER:
				return OpCode::LESS;
			case OpCode::GREATER_EQUAL:
				return OpCode::LESS_EQUAL;
			default:
				return code;
		}
	}

	/// A value where the clause wants a condition is true unless it is 0.
	Item as_condition(const Item &item) const {
		if (item.kind != Item::Kind::VALUE) {
			return item;
		}
		return line_of(item, host_.translate_filled("not {amount}", { { "amount", godot::String("0") } }));
	}

	godot::String on_one_line(const Item &item) const {
		return (item.kind == Item::Kind::ANY ? host_.translate(", or ") : host_.translate(", and ")).join(item.lines);
	}

	Item joined(const Item &first, const Item &second, Item::Kind kind) const {
		Item item;
		item.kind = kind;
		for (const Item *part : { &first, &second }) {
			if (part->kind == Item::Kind::CONDITION || part->kind == kind) {
				item.lines.append_array(part->lines);
			} else {
				item.lines.push_back(on_one_line(*part));
			}
		}
		return item;
	}

	const GubbinsHost &host_;
	Names names_;
	trigger::Program program_;
	std::vector<Item> stack_;
};

/// "this stays true for 5 s", "all of these are true": what `item` asks, before its lines.
godot::String asked(const GubbinsHost &host, const Item &item, double seconds) {
	const bool is_timed = seconds > 0.0;
	const char *text = is_timed ? "this stays true for {time}" : "this is true";
	if (item.kind == Item::Kind::ALL) {
		text = is_timed ? "all of these stay true for {time}" : "all of these are true";
	} else if (item.kind == Item::Kind::ANY) {
		text = is_timed ? "one of these stays true for {time}" : "one of these is true";
	}
	return host.translate_filled(text, { { "time", seconds_text(seconds) } });
}

} // namespace

godot::String raised_in_words(const GubbinsHost &host, const godot::String &trigger) {
	Reader reader(host);
	const std::optional<Item> item = reader.read(trigger);
	if (!item.has_value()) {
		return host.translate("Raised when:") + " " + trigger;
	}
	return host.translate_filled("Raised when {condition}:", { { "condition", asked(host, *item, reader.seconds()) } }) + "\n" +
			godot::String("\n").join(item->lines);
}

godot::String verified_in_words(const GubbinsHost &host, const godot::String &verify, const godot::String &trigger) {
	const godot::String clause = verify.strip_edges();
	Reader reader(host);
	const std::optional<Item> item = clause.is_empty() ? std::nullopt : reader.read(clause);
	if (!item.has_value()) {
		return guidance_verify(host, clause, false);
	}
	double seconds = reader.seconds();
	if (seconds == 0.0) {
		Reader raised(host);
		if (raised.read(trigger).has_value()) {
			seconds = raised.seconds();
		}
	}
	return host.translate_filled("After the finding resolves, the fix is verified when {condition}:",
				   { { "condition", asked(host, *item, seconds) } }) +
			"\n" + godot::String("\n").join(item->lines);
}

} // namespace gubbins
