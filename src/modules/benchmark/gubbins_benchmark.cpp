#include "modules/benchmark/gubbins_benchmark.h"

#include <godot_cpp/classes/resource_uid.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include "core/text.h"
#include "modules/gpu_passes/gubbins_gpu_pass_run.h"

namespace gubbins {

static_assert(static_cast<int>(benchmark::RunStatistic::MEAN) == GubbinsBenchmarkLimit::STATISTIC_MEAN);
static_assert(static_cast<int>(benchmark::RunStatistic::MEDIAN) == GubbinsBenchmarkLimit::STATISTIC_MEDIAN);
static_assert(static_cast<int>(benchmark::RunStatistic::P95) == GubbinsBenchmarkLimit::STATISTIC_P95);
static_assert(static_cast<int>(benchmark::RunStatistic::P99) == GubbinsBenchmarkLimit::STATISTIC_P99);
static_assert(static_cast<int>(benchmark::RunStatistic::WORST) == GubbinsBenchmarkLimit::STATISTIC_WORST);
static_assert(static_cast<int>(benchmark::RunStatistic::LOW_1) == GubbinsBenchmarkLimit::STATISTIC_LOW_1);
static_assert(static_cast<int>(benchmark::RunStatistic::LOW_01) == GubbinsBenchmarkLimit::STATISTIC_LOW_01);

namespace {

/// The `res://` path of a scene named by its `uid://`, which is how a finding names it; any other name as it is.
godot::String scene_path(const godot::String &scene) {
	if (!scene.begins_with("uid://")) {
		return scene;
	}
	godot::ResourceUID *ids = godot::ResourceUID::get_singleton();
	const int64_t id = ids->text_to_id(scene);
	return id != godot::ResourceUID::INVALID_ID && ids->has_id(id) ? ids->get_id_path(id) : scene;
}

} // namespace

void GubbinsBenchmarkCondition::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("set_id", "id"), &GubbinsBenchmarkCondition::set_id);
	ClassDB::bind_method(D_METHOD("get_id"), &GubbinsBenchmarkCondition::get_id);
	ClassDB::bind_method(D_METHOD("set_options", "options"), &GubbinsBenchmarkCondition::set_options);
	ClassDB::bind_method(D_METHOD("get_options"), &GubbinsBenchmarkCondition::get_options);
	ClassDB::bind_method(
			D_METHOD("set_engine_arguments", "arguments"), &GubbinsBenchmarkCondition::set_engine_arguments);
	ClassDB::bind_method(D_METHOD("get_engine_arguments"), &GubbinsBenchmarkCondition::get_engine_arguments);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "id"), "set_id", "get_id");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "options"), "set_options", "get_options");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "engine_arguments"), "set_engine_arguments",
			"get_engine_arguments");
}

void GubbinsBenchmarkLimit::set_statistic(const godot::Variant &statistic) {
	const bool is_word = statistic.get_type() == godot::Variant::STRING || statistic.get_type() == godot::Variant::STRING_NAME;
	for (std::size_t index = 0; index < benchmark::RUN_STATISTIC_NAMES.size(); ++index) {
		if (is_word ? godot::String(statistic) == string_of(benchmark::RUN_STATISTIC_NAMES[index]) :
					  statistic == godot::Variant(static_cast<int64_t>(index))) {
			statistic_ = static_cast<Statistic>(index);
			unknown_statistic_ = godot::String();
			return;
		}
	}
	// As it is written in a file, so that an empty word is a fault too.
	unknown_statistic_ = godot::UtilityFunctions::var_to_str(statistic);
}

void GubbinsBenchmarkLimit::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("set_figure", "figure"), &GubbinsBenchmarkLimit::set_figure);
	ClassDB::bind_method(D_METHOD("get_figure"), &GubbinsBenchmarkLimit::get_figure);
	ClassDB::bind_method(D_METHOD("set_statistic", "statistic"), &GubbinsBenchmarkLimit::set_statistic);
	ClassDB::bind_method(D_METHOD("get_statistic"), &GubbinsBenchmarkLimit::get_statistic);
	ClassDB::bind_method(D_METHOD("set_maximum", "maximum"), &GubbinsBenchmarkLimit::set_maximum);
	ClassDB::bind_method(D_METHOD("get_maximum"), &GubbinsBenchmarkLimit::get_maximum);
	ClassDB::bind_method(D_METHOD("set_conditions", "conditions"), &GubbinsBenchmarkLimit::set_conditions);
	ClassDB::bind_method(D_METHOD("get_conditions"), &GubbinsBenchmarkLimit::get_conditions);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "figure"), "set_figure", "get_figure");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "statistic", godot::PROPERTY_HINT_ENUM,
						 "Mean,Median,95th percentile,99th percentile,Worst,1 % low,0.1 % low"),
			"set_statistic", "get_statistic");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "maximum"), "set_maximum", "get_maximum");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "conditions"), "set_conditions", "get_conditions");
	BIND_ENUM_CONSTANT(STATISTIC_MEAN);
	BIND_ENUM_CONSTANT(STATISTIC_MEDIAN);
	BIND_ENUM_CONSTANT(STATISTIC_P95);
	BIND_ENUM_CONSTANT(STATISTIC_P99);
	BIND_ENUM_CONSTANT(STATISTIC_WORST);
	BIND_ENUM_CONSTANT(STATISTIC_LOW_1);
	BIND_ENUM_CONSTANT(STATISTIC_LOW_01);
}

GubbinsBenchmark::GubbinsBenchmark() {
	for (const char *id : { "draw_calls", "primitives", "objects", "nodes", "static_memory", "video_memory" }) {
		figures_.push_back(id);
	}
}

void GubbinsBenchmark::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("set_id", "id"), &GubbinsBenchmark::set_id);
	ClassDB::bind_method(D_METHOD("get_id"), &GubbinsBenchmark::get_id);
	ClassDB::bind_method(D_METHOD("set_version", "version"), &GubbinsBenchmark::set_version);
	ClassDB::bind_method(D_METHOD("get_version"), &GubbinsBenchmark::get_version);
	ClassDB::bind_method(D_METHOD("set_scene", "path"), &GubbinsBenchmark::set_scene);
	ClassDB::bind_method(D_METHOD("get_scene"), &GubbinsBenchmark::get_scene);
	ClassDB::bind_method(D_METHOD("set_starter", "starter"), &GubbinsBenchmark::set_starter);
	ClassDB::bind_method(D_METHOD("get_starter"), &GubbinsBenchmark::get_starter);
	ClassDB::bind_method(D_METHOD("set_warm_up", "frames"), &GubbinsBenchmark::set_warm_up);
	ClassDB::bind_method(D_METHOD("get_warm_up"), &GubbinsBenchmark::get_warm_up);
	ClassDB::bind_method(D_METHOD("set_frames", "frames"), &GubbinsBenchmark::set_frames);
	ClassDB::bind_method(D_METHOD("get_frames"), &GubbinsBenchmark::get_frames);
	ClassDB::bind_method(D_METHOD("set_conditions", "conditions"), &GubbinsBenchmark::set_conditions);
	ClassDB::bind_method(D_METHOD("get_conditions"), &GubbinsBenchmark::get_conditions);
	ClassDB::bind_method(D_METHOD("set_limits", "limits"), &GubbinsBenchmark::set_limits);
	ClassDB::bind_method(D_METHOD("get_limits"), &GubbinsBenchmark::get_limits);
	ClassDB::bind_method(D_METHOD("set_figures", "ids"), &GubbinsBenchmark::set_figures);
	ClassDB::bind_method(D_METHOD("get_figures"), &GubbinsBenchmark::get_figures);
	ClassDB::bind_method(D_METHOD("set_random_seed", "seed"), &GubbinsBenchmark::set_random_seed);
	ClassDB::bind_method(D_METHOD("get_random_seed"), &GubbinsBenchmark::get_random_seed);
	ClassDB::bind_method(D_METHOD("set_fixed_fps", "fps"), &GubbinsBenchmark::set_fixed_fps);
	ClassDB::bind_method(D_METHOD("get_fixed_fps"), &GubbinsBenchmark::get_fixed_fps);
	ClassDB::bind_method(D_METHOD("set_max_fps", "fps"), &GubbinsBenchmark::set_max_fps);
	ClassDB::bind_method(D_METHOD("get_max_fps"), &GubbinsBenchmark::get_max_fps);
	ClassDB::bind_method(D_METHOD("set_renderer_passes", "measured"), &GubbinsBenchmark::set_renderer_passes);
	ClassDB::bind_method(D_METHOD("get_renderer_passes"), &GubbinsBenchmark::get_renderer_passes);
	ClassDB::bind_method(D_METHOD("set_time_limit_s", "seconds"), &GubbinsBenchmark::set_time_limit_s);
	ClassDB::bind_method(D_METHOD("get_time_limit_s"), &GubbinsBenchmark::get_time_limit_s);
	ClassDB::bind_method(D_METHOD("get_condition_ids"), &GubbinsBenchmark::get_condition_ids);
	ClassDB::bind_method(D_METHOD("find_condition", "id"), &GubbinsBenchmark::find_condition);
	ClassDB::bind_method(D_METHOD("get_problems"), &GubbinsBenchmark::get_problems);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "id"), "set_id", "get_id");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "version", godot::PROPERTY_HINT_RANGE, "1,1000,1,or_greater"),
			"set_version", "get_version");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "scene", godot::PROPERTY_HINT_FILE, "*.tscn,*.scn"), "set_scene",
			"get_scene");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "starter", godot::PROPERTY_HINT_RESOURCE_TYPE, "Script"), "set_starter",
			"get_starter");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "warm_up"), "set_warm_up", "get_warm_up");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "frames"), "set_frames", "get_frames");
	ADD_PROPERTY(PropertyInfo(
						 Variant::ARRAY, "conditions", godot::PROPERTY_HINT_ARRAY_TYPE, "GubbinsBenchmarkCondition"),
			"set_conditions", "get_conditions");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "limits", godot::PROPERTY_HINT_ARRAY_TYPE, "GubbinsBenchmarkLimit"),
			"set_limits", "get_limits");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "figures"), "set_figures", "get_figures");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "random_seed"), "set_random_seed", "get_random_seed");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "fixed_fps"), "set_fixed_fps", "get_fixed_fps");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_fps"), "set_max_fps", "get_max_fps");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "renderer_passes"), "set_renderer_passes", "get_renderer_passes");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "time_limit_s"), "set_time_limit_s", "get_time_limit_s");
}

godot::PackedStringArray GubbinsBenchmark::get_condition_ids() const {
	godot::PackedStringArray ids;
	for (int64_t index = 0; index < conditions_.size(); ++index) {
		const godot::Ref<GubbinsBenchmarkCondition> condition = conditions_[index];
		if (condition.is_valid()) {
			ids.push_back(condition->get_id());
		}
	}
	if (ids.is_empty()) {
		ids.push_back(ONLY_CONDITION);
	}
	return ids;
}

godot::Ref<GubbinsBenchmarkCondition> GubbinsBenchmark::find_condition(const godot::String &id) const {
	for (int64_t index = 0; index < conditions_.size(); ++index) {
		const godot::Ref<GubbinsBenchmarkCondition> condition = conditions_[index];
		if (condition.is_valid() && condition->get_id() == id) {
			return condition;
		}
	}
	return {};
}

godot::PackedStringArray GubbinsBenchmark::get_problems() const {
	godot::PackedStringArray problems;
	if (!id_.is_valid_filename()) {
		problems.push_back("The benchmark needs an id that can name a file.");
	}
	if (frames_ < 1 || frames_ > GubbinsGpuPassRun::MAX_FRAMES) {
		problems.push_back(godot::vformat("A run has 1 to %d frames (%d asked).", GubbinsGpuPassRun::MAX_FRAMES, frames_));
	}
	if (warm_up_ < 0) {
		problems.push_back("The warm-up is 0 frames or more.");
	}
	if (!scene_.is_empty() && !scene_.begins_with("res://") && !scene_.begins_with("uid://")) {
		problems.push_back("The scene is a res:// or uid:// path.");
	}
	const godot::PackedStringArray ids = get_condition_ids();
	for (int64_t index = 0; index < ids.size(); ++index) {
		if (ids[index].is_empty()) {
			problems.push_back(godot::vformat("Condition %d has no id.", index));
		} else if (ids.find(ids[index]) != index) {
			problems.push_back(godot::vformat("Two conditions have the id %s.", ids[index]));
		}
	}
	for (int64_t index = 0; index < limits_.size(); ++index) {
		const godot::Ref<GubbinsBenchmarkLimit> limit = limits_[index];
		if (limit.is_null() || limit->get_figure().is_empty()) {
			problems.push_back(godot::vformat("Limit %d names no figure.", index));
			continue;
		}
		if (!limit->unknown_statistic().is_empty()) {
			godot::PackedStringArray words;
			for (const std::string_view word : benchmark::RUN_STATISTIC_NAMES) {
				words.push_back(string_of(word));
			}
			problems.push_back(godot::vformat("The limit of %s has an unknown statistic, %s. It is one of %s, or 0 to %d.",
					limit->get_figure(), limit->unknown_statistic(), godot::String(", ").join(words), words.size() - 1));
		}
		for (const godot::String &id : limit->get_conditions()) {
			if (!ids.has(id)) {
				problems.push_back(godot::vformat("The limit of %s names an unknown condition, %s.", limit->get_figure(), id));
			}
		}
	}
	return problems;
}

godot::Dictionary GubbinsBenchmark::to_dictionary() const {
	godot::Dictionary fields;
	fields["id"] = id_;
	fields["version"] = version_;
	fields["scene"] = scene_path(scene_);
	fields["warm_up"] = warm_up_;
	fields["frames"] = frames_;
	fields["random_seed"] = random_seed_;
	fields["fixed_fps"] = fixed_fps_;
	fields["renderer_passes"] = renderer_passes_;
	return fields;
}

} // namespace gubbins
