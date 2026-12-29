#include "modules/remote/watch_calls.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/scene_tree_timer.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/logic/secrets.h"
#include "core/running_tree.h"
#include "core/text.h"
#include "modules/remote/logic/kept_runs.h"
#include "modules/remote/logic/recorded_run.h"
#include "modules/remote/logic/value_record.h"
#include "modules/remote/node_access.h"
#include "modules/remote/platform/system.h"
#include "modules/remote/time_control.h"

namespace gubbins::remote {

namespace {

using Clock = std::chrono::steady_clock;

constexpr std::int64_t DEFAULT_STEPS = 600;
constexpr std::int64_t MOST_STEPS = 36'000;
constexpr std::size_t MOST_VALUES = 16;
/// The most lines of single steps in one answer.
constexpr std::int64_t MOST_LINES = 2'000;
constexpr std::int64_t MOST_WAIT_MS = 50'000;

/// Takes `value` apart. Its kind is `NONE` for one that is no number and no row of numbers.
Reading take_apart(const godot::Variant &value) {
	Reading reading;
	const auto fill = [&reading](ValueKind kind, const auto &vector, std::size_t count, bool has_length, Precision precision = Precision::MEASURED) {
		double squares = 0.0;
		for (std::size_t part = 0; part < count; ++part) {
			reading.parts[part] = static_cast<double>(vector[static_cast<int>(part)]);
			squares += reading.parts[part] * reading.parts[part];
		}
		if (has_length) {
			reading.parts[count] = std::sqrt(squares);
		}
		reading.kind = kind;
		reading.precision = precision;
	};
	switch (value.get_type()) {
		case godot::Variant::BOOL:
			reading = { ValueKind::NUMBER, { static_cast<bool>(value) ? 1.0 : 0.0 }, Precision::EXACT };
			break;
		case godot::Variant::INT:
			reading.whole = static_cast<std::int64_t>(value);
			reading.kind = ValueKind::NUMBER;
			reading.parts[0] = static_cast<double>(reading.whole);
			reading.precision = Precision::WHOLE;
			break;
		case godot::Variant::FLOAT:
			reading = { ValueKind::NUMBER, { static_cast<double>(value) } };
			break;
		case godot::Variant::VECTOR2:
			fill(ValueKind::VECTOR2, static_cast<godot::Vector2>(value), 2, true);
			break;
		case godot::Variant::VECTOR2I:
			fill(ValueKind::VECTOR2, static_cast<godot::Vector2i>(value), 2, true, Precision::EXACT);
			break;
		case godot::Variant::VECTOR3:
			fill(ValueKind::VECTOR3, static_cast<godot::Vector3>(value), 3, true);
			break;
		case godot::Variant::VECTOR3I:
			fill(ValueKind::VECTOR3, static_cast<godot::Vector3i>(value), 3, true, Precision::EXACT);
			break;
		case godot::Variant::VECTOR4:
			fill(ValueKind::VECTOR4, static_cast<godot::Vector4>(value), 4, true);
			break;
		case godot::Variant::VECTOR4I:
			fill(ValueKind::VECTOR4, static_cast<godot::Vector4i>(value), 4, true, Precision::EXACT);
			break;
		case godot::Variant::COLOR:
			fill(ValueKind::COLOUR, static_cast<godot::Color>(value), 4, false);
			break;
		case godot::Variant::QUATERNION:
			fill(ValueKind::QUATERNION, static_cast<godot::Quaternion>(value), 4, false);
			break;
		default:
			break;
	}
	return reading;
}

/// What an agent can name in place of a value that is no number.
std::string part_advice(const std::string &property, godot::Variant::Type type) {
	switch (type) {
		case godot::Variant::TRANSFORM2D:
		case godot::Variant::TRANSFORM3D:
			return " Name a part of it, such as " + property + ":origin.";
		case godot::Variant::BASIS:
			return " Name a part of it, such as " + property + ":x.";
		case godot::Variant::RECT2:
		case godot::Variant::RECT2I:
		case godot::Variant::AABB:
			return " Name a part of it, such as " + property + ":position.";
		case godot::Variant::OBJECT:
			return " Name a property of the object, such as " + property + ":name_of_the_property.";
		default:
			return " A record takes numbers, yes or no, vectors, colours and quaternions.";
	}
}

/// A value and the node that has it.
struct Source {
	godot::NodePath path;
	/// `position:x` is the x of the position.
	std::vector<godot::StringName> names;
	godot::ObjectID node;
	/// Where the node was when it was found.
	std::string found_at;

	/// Reads the property of `holder`. Nothing of the node is used after this, because a getter of the game may free it.
	godot::Variant read(const godot::Node *holder, bool &is_there) const {
		godot::Variant value(holder);
		is_there = true;
		for (std::size_t index = 0; is_there && index < names.size(); ++index) {
			value = value.get_named(names[index], is_there);
		}
		return value;
	}
	/// The node that was found, as long as it is in the tree.
	const godot::Node *known() const {
		const auto *found = godot::Object::cast_to<godot::Node>(godot::ObjectDB::get_instance(node));
		return found != nullptr && found->is_inside_tree() ? found : nullptr;
	}
};

/// Writes the finished records on a thread of its own, because a large one takes longer than a frame. All calls are the
/// main thread's.
class RunKeeper {
public:
	static void open(std::string folder, std::string id) {
		folder_ = std::move(folder);
		id_ = std::move(id);
	}
	static void keep(std::shared_ptr<const ValueRecord> record) {
		if (folder_.empty() || record->steps() == 0) {
			return;
		}
		wait();
		writer_ = std::thread([folder = folder_, id = id_, record = std::move(record)] {
			name_this_thread("Pitwall record");
			keep_run(folder, id, *record);
		});
	}
	/// The game begins another record, so its last one is no longer the one that it had at its end.
	static void forget() {
		wait();
		if (!folder_.empty()) {
			forget_run(folder_, id_);
		}
	}
	static void close() {
		wait();
		folder_.clear();
	}

private:
	static void wait() {
		if (writer_.joinable()) {
			writer_.join();
		}
	}

	static std::string folder_;
	static std::string id_;
	static std::thread writer_;
};

std::string RunKeeper::folder_;
std::string RunKeeper::id_;
std::thread RunKeeper::writer_;

/// The one record of the game. All of it is the main thread's. While none runs, nothing of it is connected.
class Watch {
public:
	static bool is_running() { return watch_ != nullptr && watch_->runs_; }
	static Watch *last() { return watch_.get(); }

	static void begin(std::vector<Source> sources, std::vector<WatchedValue> values, std::int64_t steps) {
		RunKeeper::forget();
		watch_ = std::make_unique<Watch>(std::move(sources), std::move(values), steps);
		TimeControl::on_each_step(&Watch::on_step_begins);
	}
	static void end() {
		if (is_running()) {
			watch_->runs_ = false;
			TimeControl::on_each_step(nullptr);
			RunKeeper::keep(watch_->record_);
		}
	}
	static void clear() {
		end();
		watch_.reset();
	}

	Watch(std::vector<Source> sources, std::vector<WatchedValue> values, std::int64_t steps) :
			sources_(std::move(sources)), record_(std::make_shared<ValueRecord>(std::move(values), steps)) {}

	const ValueRecord &record() const { return *record_; }
	/// The record itself. Nothing changes it once it ended, so any thread may read it then.
	std::shared_ptr<const ValueRecord> shared_record() const { return record_; }
	void add_input(std::uint64_t what) { record_->add_input(what); }
	/// What the record took, for each step. The engine's own call of the timer is not in it.
	std::int64_t step_nsec() const { return record_->steps() == 0 ? 0 : nsec_ / record_->steps(); }
	/// The new paths of the nodes that were renamed or moved, else empty texts.
	std::vector<std::string> now_at() const {
		std::vector<std::string> paths;
		for (const Source &source : sources_) {
			const godot::Node *node = source.known();
			const std::string path = node == nullptr ? std::string() : path_text(*node);
			paths.push_back(path == source.found_at ? std::string() : path);
		}
		return paths;
	}

private:
	/// Reads each step at its very end. The tree runs, in this order: this signal, each `_physics_process`, the deferred
	/// calls, the timers, the tweens, and the nodes that end. The engine then runs what was deferred since. So a timer of no
	/// length that defers its call comes after all of them, and before the next `_process`.
	static void on_step_begins(godot::SceneTree &tree) {
		if (is_running()) {
			watch_->begin_step(tree);
		}
	}
	static void on_step_ends() {
		if (!is_running() || !watch_->counts_) {
			return;
		}
		watch_->counts_ = false;
		watch_->read();
		if (watch_->record_->is_full()) {
			end();
		}
	}

	void begin_step(godot::SceneTree &tree) {
		const Clock::time_point began = Clock::now();
		look_between();
		counts_ = !tree.is_paused();
		if (counts_) {
			tree.create_timer(0.0, true, true)->connect(timeout_, step_ends_, godot::Object::CONNECT_DEFERRED);
			add_time(began);
		}
	}

	void look_between() {
		// Only the step before this one can be compared.
		if (!std::exchange(just_read_, false)) {
			return;
		}
		for (std::size_t index = 0; index < sources_.size(); ++index) {
			if (const godot::Node *node = sources_[index].known()) {
				bool is_there = false;
				const Reading now = take_apart(sources_[index].read(node, is_there));
				record_->look_between(index, is_there ? now : Reading());
			}
		}
	}

	void read() {
		const Clock::time_point began = Clock::now();
		const godot::Engine *engine = godot::Engine::get_singleton();
		record_->begin_step(static_cast<std::int64_t>(engine->get_physics_frames()));
		record_->set_rate(engine->get_physics_ticks_per_second());
		for (std::size_t index = 0; index < sources_.size(); ++index) {
			Source &source = sources_[index];
			const godot::Node *node = source.known();
			if (node == nullptr) {
				node = find_node(source.path);
				if (node == nullptr) {
					record_->set_missing(index, NoValue::NO_NODE);
					continue;
				}
				if (source.node.is_valid()) {
					record_->set_replaced(index);
				}
				source.node = godot::ObjectID(node->get_instance_id());
				source.found_at = path_text(*node);
			}
			bool is_there = false;
			const Reading now = take_apart(source.read(node, is_there));
			if (is_there && now.kind != ValueKind::NONE) {
				record_->set(index, now);
			} else {
				record_->set_missing(index, NoValue::OTHER_TYPE);
			}
		}
		just_read_ = true;
		add_time(began);
	}

	void add_time(Clock::time_point began) {
		nsec_ += std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - began).count();
	}

	static std::unique_ptr<Watch> watch_;

	std::vector<Source> sources_;
	std::shared_ptr<ValueRecord> record_;
	bool runs_ = true;
	/// The game was not paused as this step began.
	bool counts_ = false;
	bool just_read_ = false;
	/// Made once, because each step needs them.
	const godot::StringName timeout_{ "timeout" };
	const godot::Callable step_ends_ = callable_mp_static(&Watch::on_step_ends);
	std::int64_t nsec_ = 0;
};

std::unique_ptr<Watch> Watch::watch_;

class WatchStartWork : public Work {
public:
	WatchStartWork(std::vector<WatchedValue> values, std::int64_t steps, bool may_be_missing) :
			values_(std::move(values)), steps_(steps), may_be_missing_(may_be_missing) {}

	Progress step() override {
		if (Watch::is_running()) {
			const ValueRecord &record = Watch::last()->record();
			refusal_ = Answer::refusal(code::BUSY, "Another record is at step " + std::to_string(record.steps()) + " of " +
							std::to_string(record.wanted_steps()) + ". Wait for its end with `read`, or use `stop`.");
			return Progress::DONE;
		}
		if (running_tree() == nullptr) {
			refusal_ = Answer::refusal(code::NOT_FOUND, "This game has no scene tree, so it has no physics steps to record.");
			return Progress::DONE;
		}
		std::vector<Source> sources;
		for (WatchedValue &value : values_) {
			std::optional<Source> source = source_of(value);
			if (!source.has_value()) {
				return Progress::DONE;
			}
			sources.push_back(std::move(*source));
		}
		Watch::begin(std::move(sources), std::move(values_), steps_);
		return Progress::DONE;
	}
	Answer answer() override { return std::move(refusal_); }

private:
	/// Finds the node, and what kind of value it has. Nothing with a refusal.
	std::optional<Source> source_of(WatchedValue &value) {
		Source source;
		source.path = godot::NodePath(string_of(value.path));
		for (std::size_t at = 0; at <= value.property.size();) {
			const std::size_t end = std::min(value.property.find(':', at), value.property.size());
			source.names.emplace_back(string_of(value.property.substr(at, end - at)));
			at = end + 1;
		}
		const godot::Node *node = find_node(source.path);
		if (node == nullptr) {
			if (may_be_missing_) {
				return source;
			}
			node_at(value.path, refusal_);
			refusal_.text += " If it comes later, pass `may_be_missing`.";
			return std::nullopt;
		}
		source.node = godot::ObjectID(node->get_instance_id());
		source.found_at = path_text(*node);
		bool is_there = false;
		const godot::Variant now = source.read(node, is_there);
		if (!is_there) {
			refusal_ = Answer::refusal(code::NOT_FOUND, value.path + " has no property " + value.property + ". Use `inspect` with `view` node to see what it has.");
			return std::nullopt;
		}
		value.kind = take_apart(now).kind;
		if (value.kind == ValueKind::NONE) {
			refusal_ = Answer::refusal(code::BAD_VALUE, value.path + " " + value.property + " is of the type " +
							utf8_of(godot::Variant::get_type_name(now.get_type())) + "." + part_advice(value.property, now.get_type()));
			return std::nullopt;
		}
		if (value.has_range && ranged_part(value.kind) == MOST_PARTS) {
			refusal_ = Answer::refusal(code::BAD_VALUE, "A range of " + value.path + " " + value.property + " needs one part, such as " + value.property + ":" +
							part_name(value.kind, 0) + ".");
			return std::nullopt;
		}
		return source;
	}

	std::vector<WatchedValue> values_;
	const std::int64_t steps_;
	const bool may_be_missing_;
	Answer refusal_;
};

Answer no_record() {
	return Answer::refusal(code::NOT_FOUND, "This game has no record. Begin one with `start`.");
}

/// Gives the figures of the record, or the lines of some steps. It waits for the end of a record that goes on, or for the
/// last of the steps.
class WatchReadWork : public Work {
public:
	struct Request {
		bool stops = false;
		std::int64_t wait_ms = 0;
		std::optional<std::int64_t> from;
		std::optional<std::int64_t> to;
	};
	explicit WatchReadWork(const Request &request) : request_(request) {}

	Progress step() override {
		const Watch *watch = Watch::last();
		if (watch == nullptr) {
			refusal_ = no_record();
			return Progress::DONE;
		}
		if (!waits_until_.has_value()) {
			waits_until_ = Clock::now() + std::chrono::milliseconds(request_.wait_ms);
		}
		if (request_.stops) {
			Watch::end();
		}
		// In a paused game, nothing comes until somebody steps it.
		is_held_ = TimeControl::paused_by() != PausedBy::NOBODY && !TimeControl::is_stepping();
		const bool has_steps = request_.to.has_value() && *request_.to <= watch->record().steps();
		if (Watch::is_running() && !is_held_ && !has_steps && Clock::now() < *waits_until_) {
			return Progress::NEXT_FRAME;
		}
		const ValueRecord &record = watch->record();
		has_lines_ = request_.from.has_value() || request_.to.has_value();
		if (has_lines_) {
			lines_ = record.lines(request_.from.value_or(1), request_.to.value_or(record.steps()), MOST_LINES);
		}
		steps_ = record.steps();
		figures_ = record.figures();
		now_at_ = watch->now_at();
		fields_ = { { "runs", Watch::is_running() }, { "held", is_held_ }, { "steps", record.steps() }, { "wanted", record.wanted_steps() },
			{ "dropped", record.dropped() }, { "first_frame", record.first_frame() }, { "last_frame", record.last_frame() },
			{ "step_ns", watch->step_nsec() } };
		return Progress::DONE;
	}
	Answer answer() override {
		if (!refusal_.code.empty()) {
			return std::move(refusal_);
		}
		Answer answer;
		answer.fields = std::move(fields_);
		const auto count = [this](auto is_one) { return static_cast<std::int64_t>(std::count_if(figures_.begin(), figures_.end(), is_one)); };
		answer.fields.emplace_back("ranged", count([](const ValueFigures &one) { return one.value.has_range; }));
		answer.fields.emplace_back("outside", count([](const ValueFigures &one) { return one.is_outside(); }));
		answer.fields.emplace_back("not_finite", count([](const ValueFigures &one) { return one.is_not_finite(); }));
		if (has_lines_) {
			answer.fields.emplace_back("lines", static_cast<std::int64_t>(lines_.frames.size()));
			answer.fields.emplace_back("first_line", lines_.first);
			answer.long_text = lines_text(lines_);
		} else {
			answer.long_text = figures_text(figures_, steps_, now_at_);
		}
		return answer;
	}

private:
	const Request request_;
	std::optional<Clock::time_point> waits_until_;
	bool is_held_ = false;
	bool has_lines_ = false;
	std::int64_t steps_ = 0;
	ValueRecord::Lines lines_;
	std::vector<ValueFigures> figures_;
	std::vector<std::string> now_at_;
	std::vector<std::pair<const char *, Answer::Value>> fields_;
	Answer refusal_;
};

/// Gives the numbers of the record as they are, for a comparison with another run.
class WatchNumbersWork : public Work {
public:
	Progress step() override {
		if (const Watch *watch = Watch::last(); watch == nullptr) {
			refusal_ = no_record();
		} else if (Watch::is_running()) {
			refusal_ = Answer::refusal(code::BUSY, "The record is at step " + std::to_string(watch->record().steps()) + " of " +
							std::to_string(watch->record().wanted_steps()) + ". Wait for its end with `read`, or use `stop`.");
		} else {
			record_ = watch->shared_record();
		}
		return Progress::DONE;
	}
	Answer answer() override {
		if (record_ == nullptr) {
			return std::move(refusal_);
		}
		Answer answer;
		answer.block = packed_run(*record_);
		return answer;
	}

private:
	std::shared_ptr<const ValueRecord> record_;
	Answer refusal_;
};

std::unique_ptr<Work> start_work(const JsonObject &arguments, Answer &refusal) {
	std::vector<WatchedValue> values;
	for (const JsonObject &one : arguments.objects("values")) {
		WatchedValue value;
		value.path = one.text("path").value_or("");
		value.property = one.text("property").value_or("");
		if (value.path.empty() || value.property.empty()) {
			refusal = Answer::refusal(code::BAD_VALUE, "Each of `values` needs a `path` and a `property`.");
			return nullptr;
		}
		for (std::size_t at = 0; at <= value.property.size();) {
			const std::size_t end = std::min(value.property.find(':', at), value.property.size());
			if (logic::is_secret_name(value.property.substr(at, end - at))) {
				refusal = Answer::refusal(code::NOT_ALLOWED, "The name " + value.property + " says that its value is private, so it is not recorded.");
				return nullptr;
			}
			at = end + 1;
		}
		const std::optional<double> least = one.real("min");
		const std::optional<double> most = one.real("max");
		value.has_range = least.has_value() || most.has_value();
		value.least = least.value_or(value.least);
		value.most = most.value_or(value.most);
		if (value.least > value.most) {
			refusal = Answer::refusal(code::BAD_VALUE, "`min` of " + value.path + " " + value.property + " is larger than its `max`.");
			return nullptr;
		}
		values.push_back(std::move(value));
	}
	if (values.empty() || values.size() > MOST_VALUES) {
		refusal = Answer::refusal(code::BAD_VALUE, "`start` needs 1 to " + std::to_string(MOST_VALUES) + " `values`.");
		return nullptr;
	}
	return std::make_unique<WatchStartWork>(std::move(values), std::clamp(arguments.number("steps").value_or(DEFAULT_STEPS), std::int64_t{ 1 }, MOST_STEPS),
			arguments.flag("may_be_missing").value_or(false));
}

} // namespace

void add_watch_calls(std::vector<Call> &calls) {
	calls.push_back({ "watch_start", nullptr, &start_work });
	calls.push_back({ "watch_read", nullptr, [](const JsonObject &arguments, Answer &refusal) -> std::unique_ptr<Work> {
						 if (arguments.number("from").value_or(1) > arguments.number("to").value_or(MOST_STEPS)) {
							 refusal = Answer::refusal(code::BAD_VALUE, "`from` is larger than `to`.");
							 return nullptr;
						 }
						 return std::make_unique<WatchReadWork>(WatchReadWork::Request{ false,
								 std::clamp(arguments.number("wait_ms").value_or(0), std::int64_t{ 0 }, MOST_WAIT_MS), arguments.number("from"), arguments.number("to") });
					 } });
	calls.push_back({ "watch_numbers", nullptr, [](const JsonObject &, Answer &) -> std::unique_ptr<Work> { return std::make_unique<WatchNumbersWork>(); } });
	calls.push_back({ "watch_stop", nullptr, [](const JsonObject &, Answer &) -> std::unique_ptr<Work> {
						 WatchReadWork::Request request;
						 request.stops = true;
						 return std::make_unique<WatchReadWork>(request);
					 } });
}

void note_input(std::uint64_t what) {
	if (Watch::is_running()) {
		Watch::last()->add_input(what);
	}
}

void keep_records(std::string folder, std::string id) {
	RunKeeper::open(std::move(folder), std::move(id));
}

void clear_watch() {
	Watch::clear();
	RunKeeper::close();
}

} // namespace gubbins::remote
