#include "modules/remote/logic/watch_plan.h"

#include <algorithm>
#include <array>
#include <utility>

#include "core/logic/trigger_compiler.h"

namespace gubbins::remote {

namespace {

constexpr std::array<std::string_view, static_cast<std::size_t>(WatchOn::COUNT)> ON_NAMES{ "figure", "log", "finding", "long_frame", "person", "budget" };
constexpr std::string_view VALUE_PREFIX = "value.";
constexpr std::size_t MOST_NAME = 40;
constexpr std::size_t MOST_WHEN = 500;
constexpr std::size_t MOST_MATCH = 200;
constexpr std::size_t MOST_KEY = 40;

bool is_plain_name(std::string_view name) {
	return !name.empty() && name.size() <= MOST_NAME && std::all_of(name.begin(), name.end(), [](char letter) {
		return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9') || letter == '_' || letter == '-';
	});
}

/// Gives each name of the condition a column. Whether a figure has that id, the main thread finds out.
class Columns : public trigger::MetricResolver {
public:
	explicit Columns(std::vector<std::string> &columns) : columns_(&columns) {}

	std::optional<std::uint32_t> resolve(std::string_view id) override {
		const auto known = std::find(columns_->begin(), columns_->end(), id);
		if (known != columns_->end()) {
			return static_cast<std::uint32_t>(known - columns_->begin());
		}
		if (id.starts_with(VALUE_PREFIX) || columns_->size() == WatchPlan::MOST_COLUMNS) {
			return std::nullopt;
		}
		columns_->emplace_back(id);
		return static_cast<std::uint32_t>(columns_->size() - 1);
	}

private:
	std::vector<std::string> *columns_;
};

bool is_less(trigger::OpCode code) {
	return code == trigger::OpCode::LESS || code == trigger::OpCode::LESS_EQUAL;
}

bool is_greater(trigger::OpCode code) {
	return code == trigger::OpCode::GREATER || code == trigger::OpCode::GREATER_EQUAL;
}

/// Finds the column that the first comparison judges, and whether that is true for its high values.
void find_worst(WatchPlan &plan) {
	using trigger::OpCode;
	// What the stack holds while the program runs: the first column in each value, or none, and whether a minus turned it.
	struct Side {
		std::optional<std::size_t> column;
		bool is_turned = false;
	};
	std::vector<Side> stack;
	bool is_found = false;
	for (const trigger::Op &op : plan.program.ops) {
		switch (op.code) {
			case OpCode::CONSTANT:
				stack.push_back({});
				continue;
			case OpCode::METRIC:
				plan.worst_column = is_found ? plan.worst_column : op.operand;
				is_found = true;
				stack.push_back({ op.operand });
				continue;
			case OpCode::NEGATE:
				stack.back().is_turned = !stack.back().is_turned;
				continue;
			case OpCode::NOT:
			case OpCode::SLOPE:
			case OpCode::CHANGED:
				continue;
			default:
				break;
		}
		const Side right = stack.back();
		stack.pop_back();
		const Side left = stack.back();
		if (is_less(op.code) || is_greater(op.code)) {
			if (left.column.has_value() || right.column.has_value()) {
				const Side &side = left.column.has_value() ? left : right;
				plan.worst_column = *side.column;
				// A `not` behind it turns the direction too.
				const auto place = static_cast<std::size_t>(&op - plan.program.ops.data());
				const bool is_denied = place + 1 < plan.program.ops.size() && plan.program.ops[place + 1].code == OpCode::NOT;
				plan.higher_is_worse = (is_greater(op.code) == left.column.has_value()) != (side.is_turned != is_denied);
			}
			return;
		}
		stack.back() = left.column.has_value() ? left : right;
		if (op.code == OpCode::SUBTRACT && !left.column.has_value()) {
			stack.back().is_turned = !stack.back().is_turned;
		}
	}
}

std::string number_problem(const char *name, std::int64_t least, std::int64_t most) {
	return std::string("`") + name + "` is from " + std::to_string(least) + " to " + std::to_string(most) + ".";
}

bool read_values(const JsonObject &arguments, WatchPlan &plan, std::string &problem) {
	const std::vector<JsonObject> values = arguments.objects("values");
	if (values.size() > WatchPlan::MOST_NODE_VALUES) {
		problem = "A watch reads at most " + std::to_string(WatchPlan::MOST_NODE_VALUES) + " values of nodes.";
		return false;
	}
	for (const JsonObject &value : values) {
		const std::string name(value.text("name").value_or(""));
		WatchPlan::NodeNumber number{ plan.columns.size(), std::string(value.text("path").value_or("")), std::string(value.text("property").value_or("")) };
		if (!is_plain_name(name) || number.path.empty() || number.property.empty()) {
			problem = "Each of `values` needs a `name` of letters, digits, _ and -, a `path` and a `property`.";
			return false;
		}
		std::string column = std::string(VALUE_PREFIX) + name;
		if (std::find(plan.columns.begin(), plan.columns.end(), column) != plan.columns.end()) {
			problem = "Two of `values` have the name " + name + ".";
			return false;
		}
		plan.columns.push_back(std::move(column));
		plan.values.push_back(std::move(number));
	}
	return true;
}

bool read_condition(const JsonObject &arguments, WatchPlan &plan, std::string &problem) {
	plan.when = arguments.text("when").value_or("");
	if (plan.on != WatchOn::FIGURE) {
		if (!plan.when.empty()) {
			problem = "Only a watch on figures takes `when`. For the others use `match`, `severity`, `over_ms` or `key`.";
			return false;
		}
		return true;
	}
	if (plan.when.empty() || plan.when.size() > MOST_WHEN) {
		problem = "Give `when`: a condition of at most " + std::to_string(MOST_WHEN) + " characters, such as frame.mean > 20 for 2s.";
		return false;
	}
	Columns columns(plan.columns);
	trigger::CompileError error;
	if (!trigger::compile(plan.when, trigger::ExpressionKind::TRIGGER, columns, plan.program, error)) {
		problem = "`when` has a fault at character " + std::to_string(error.column) + ": " + error.reason + " A name `value.x` needs an entry x in `values`, and a watch reads at most " +
				std::to_string(WatchPlan::MOST_COLUMNS) + " names.";
		return false;
	}
	if (plan.columns.empty()) {
		problem = "`when` reads no figure and no value, so it can never change.";
		return false;
	}
	find_worst(plan);
	return true;
}

bool read_filters(const JsonObject &arguments, WatchPlan &plan, std::string &problem) {
	plan.match = arguments.text("match").value_or("");
	if (plan.match.size() > MOST_MATCH) {
		problem = "`match` has at most " + std::to_string(MOST_MATCH) + " characters.";
		return false;
	}
	if (!plan.match.empty() && (plan.on == WatchOn::FIGURE || plan.on == WatchOn::PERSON || plan.on == WatchOn::BUDGET)) {
		problem = plan.on == WatchOn::FIGURE ? "A watch on figures takes `when`, and no `match`." : plan.on == WatchOn::PERSON ? "A watch on the person takes `key`, and no `match`." : "A watch on the budgets takes `names`, and no `match`.";
		return false;
	}
	plan.key = arguments.text("key").value_or("");
	if (plan.key.size() > MOST_KEY || (!plan.key.empty() && plan.on != WatchOn::PERSON)) {
		problem = "`key` is the name of a key, and only for a watch on person.";
		return false;
	}
	plan.takes_pictures = arguments.flag("allow_picture").value_or(false);
	// An agent wants the errors of a log, but each finding of the rules.
	const std::string_view severity = arguments.text("severity").value_or(plan.on == WatchOn::LOG ? "error" : "info");
	if (severity == "error" || severity == "critical") {
		plan.least = WatchSeverity::MOST;
	} else if (severity == "warning") {
		plan.least = WatchSeverity::WARNING;
	} else if (severity != "info") {
		problem = "`severity` is info, warning or error.";
		return false;
	}
	plan.over_ms = arguments.real("over_ms").value_or(0.0);
	if (plan.over_ms < 0.0 || (plan.over_ms > 0.0 && plan.on != WatchOn::LONG_FRAME)) {
		problem = "`over_ms` is above 0, and only for a watch on long_frame.";
		return false;
	}
	const std::optional<bool> long_frames = arguments.flag("long_frames");
	plan.has_long_frames = long_frames.value_or(false);
	plan.is_without_long_frames = !long_frames.value_or(true);
	plan.is_whole_run = arguments.flag("whole_run").value_or(false);
	plan.run_s = arguments.number("run_s").value_or(plan.is_whole_run ? WatchPlan::MOST_RUN_S : WatchPlan::DEFAULT_RUN_S);
	if (plan.run_s < 1 || plan.run_s > WatchPlan::MOST_RUN_S) {
		problem = number_problem("run_s", 1, WatchPlan::MOST_RUN_S);
		return false;
	}
	plan.after_s = arguments.number("after_s").value_or(plan.on == WatchOn::BUDGET ? std::min(WatchPlan::BUDGET_AFTER_S, plan.run_s - 1) : 0);
	if (plan.after_s < 0 || plan.after_s >= plan.run_s) {
		problem = "`after_s` is at least 0, and less than `run_s`.";
		return false;
	}
	if (plan.after_s > 0 && plan.on == WatchOn::PERSON) {
		problem = "A watch on the person takes no `after_s`, because the game shows the key at once.";
		return false;
	}
	return true;
}

} // namespace

std::string_view watch_on_name(WatchOn on) {
	return ON_NAMES[static_cast<std::size_t>(on)];
}

std::optional<WatchPlan> watch_plan(const JsonObject &arguments, std::string &problem) {
	WatchPlan plan;
	plan.name = arguments.text("name").value_or("");
	if (!is_plain_name(plan.name)) {
		problem = "Give `name`: at most " + std::to_string(MOST_NAME) + " letters, digits, _ and -.";
		return std::nullopt;
	}
	const auto on = std::find(ON_NAMES.begin(), ON_NAMES.end(), arguments.text("on").value_or(ON_NAMES.front()));
	if (on == ON_NAMES.end()) {
		problem = "`on` is figure, log, finding, long_frame, person or budget.";
		return std::nullopt;
	}
	plan.on = static_cast<WatchOn>(on - ON_NAMES.begin());
	if (plan.on == WatchOn::BUDGET && !arguments.objects("values").empty()) {
		problem = "A watch on the budgets takes no `values`, because only figures have a budget.";
		return std::nullopt;
	}
	if (!read_values(arguments, plan, problem) || !read_condition(arguments, plan, problem) || !read_filters(arguments, plan, problem)) {
		return std::nullopt;
	}
	const std::size_t most = plan.on == WatchOn::BUDGET ? WatchPlan::MOST_BUDGETS : WatchPlan::MOST_COLUMNS;
	for (const std::string_view name : arguments.texts("names")) {
		if (name.empty() || std::find(plan.columns.begin(), plan.columns.end(), name) != plan.columns.end()) {
			continue;
		}
		if (plan.columns.size() == most) {
			problem = "A watch reads at most " + std::to_string(most) + " figures and values together.";
			return std::nullopt;
		}
		plan.columns.emplace_back(name);
	}
	return plan;
}

} // namespace gubbins::remote
