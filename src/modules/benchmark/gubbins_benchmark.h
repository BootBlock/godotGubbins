#pragma once

#include <cstdint>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/core/binder_common.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "modules/benchmark/logic/figure_samples.h"

namespace gubbins {

/// One way a benchmark runs (a level, a system switched off): its name (`id`), what the benchmark's starter is given
/// (`options`, in the game's own words, which the suite writes into the report and never reads), and the arguments its
/// runs start the engine with (`engine_arguments`, such as `--rendering-method`, `mobile`).
class GubbinsBenchmarkCondition : public godot::Resource {
	GDCLASS(GubbinsBenchmarkCondition, godot::Resource)

protected:
	static void _bind_methods();

public:
	void set_id(const godot::String &id) { id_ = id; }
	godot::String get_id() const { return id_; }
	void set_options(const godot::Dictionary &options) { options_ = options; }
	godot::Dictionary get_options() const { return options_; }
	void set_engine_arguments(const godot::PackedStringArray &arguments) { engine_arguments_ = arguments; }
	godot::PackedStringArray get_engine_arguments() const { return engine_arguments_; }

private:
	godot::String id_;
	godot::Dictionary options_;
	godot::PackedStringArray engine_arguments_;
};

/// The most a figure may be: the figure's id (`frame`, `scope.<name>`, `gpu_pass.<path>`, `draw_calls`), the
/// `statistic` of its frames, the `maximum` in the figure's own unit (milliseconds for a time), and the ids of the
/// conditions it holds for (every one where empty).
class GubbinsBenchmarkLimit : public godot::Resource {
	GDCLASS(GubbinsBenchmarkLimit, godot::Resource)

protected:
	static void _bind_methods();

public:
	/// The statistic of a run's frames a limit reads.
	enum Statistic {
		STATISTIC_MEAN,
		STATISTIC_MEDIAN,
		STATISTIC_P95,
		STATISTIC_P99,
		STATISTIC_WORST,
		STATISTIC_LOW_1, ///< The mean of the highest 1 % of the frames.
		STATISTIC_LOW_01, ///< The mean of the highest 0.1 % of the frames.
	};

	void set_figure(const godot::String &figure) { figure_ = figure; }
	godot::String get_figure() const { return figure_; }
	/// Takes a number of `Statistic`, or its word as a report writes it (`worst`), which a benchmark written by hand has.
	void set_statistic(const godot::Variant &statistic);
	Statistic get_statistic() const { return statistic_; }
	/// What `set_statistic` was given and did not know, or empty. A limit that has one makes its benchmark faulty.
	const godot::String &unknown_statistic() const { return unknown_statistic_; }
	void set_maximum(double maximum) { maximum_ = maximum; }
	double get_maximum() const { return maximum_; }
	void set_conditions(const godot::PackedStringArray &conditions) { conditions_ = conditions; }
	godot::PackedStringArray get_conditions() const { return conditions_; }

private:
	godot::String figure_;
	Statistic statistic_ = STATISTIC_MEDIAN;
	godot::String unknown_statistic_;
	double maximum_ = 0.0;
	godot::PackedStringArray conditions_;
};

/// What to measure, the same way each time: the work (`scene`, `starter`), the frames, the conditions and the limits. A
/// text resource, run by `addons/gubbins/benchmark/run.gd`, or in a running game by `GubbinsBenchmarkRun`.
///
/// `starter` is a script with `start(tree: SceneTree, run: GubbinsBenchmarkRun, options: Dictionary)`, called on a new
/// instance of it once the scene is loaded. It may await. The run starts when it returns, and a `Dictionary` it returns
/// (the quality preset, say) is written into the report and compared with a baseline's.
class GubbinsBenchmark : public godot::Resource {
	GDCLASS(GubbinsBenchmark, godot::Resource)

protected:
	static void _bind_methods();

public:
	static constexpr int64_t DEFAULT_WARM_UP = 120;
	static constexpr int64_t DEFAULT_FRAMES = 600;
	/// The condition of a benchmark that has none of its own.
	static constexpr const char *ONLY_CONDITION = "default";

	GubbinsBenchmark();

	void set_id(const godot::String &id) { id_ = id; }
	godot::String get_id() const { return id_; }
	/// Moved by its author when its work changes: runs of two versions are not compared.
	void set_version(int64_t version) { version_ = version; }
	int64_t get_version() const { return version_; }
	void set_scene(const godot::String &path) { scene_ = path; }
	godot::String get_scene() const { return scene_; }
	void set_starter(const godot::Ref<godot::Script> &starter) { starter_ = starter; }
	godot::Ref<godot::Script> get_starter() const { return starter_; }
	/// The frames left out before a run measures, and the frames it measures.
	void set_warm_up(int64_t frames) { warm_up_ = frames; }
	int64_t get_warm_up() const { return warm_up_; }
	void set_frames(int64_t frames) { frames_ = frames; }
	int64_t get_frames() const { return frames_; }
	void set_conditions(const godot::TypedArray<GubbinsBenchmarkCondition> &conditions) { conditions_ = conditions; }
	godot::TypedArray<GubbinsBenchmarkCondition> get_conditions() const { return conditions_; }
	void set_limits(const godot::TypedArray<GubbinsBenchmarkLimit> &limits) { limits_ = limits; }
	godot::TypedArray<GubbinsBenchmarkLimit> get_limits() const { return limits_; }
	/// Further figures read each frame, by their ids in the figure catalogue (`GubbinsFigures`).
	void set_figures(const godot::PackedStringArray &ids) { figures_ = ids; }
	godot::PackedStringArray get_figures() const { return figures_; }
	/// The seed given to the engine's random numbers before the scene loads.
	void set_random_seed(int64_t seed) { random_seed_ = seed; }
	int64_t get_random_seed() const { return random_seed_; }
	/// Where above 0, each frame moves the game by 1 / `fixed_fps` seconds, so that every run plays the same frames.
	void set_fixed_fps(int64_t fps) { fixed_fps_ = fps; }
	int64_t get_fixed_fps() const { return fixed_fps_; }
	/// The frame cap of its runs (0 for none). The vertical sync is off in every run.
	void set_max_fps(int64_t fps) { max_fps_ = fps; }
	int64_t get_max_fps() const { return max_fps_; }
	/// Whether its runs start with `--gpu-profile`, so that the renderer's own passes and the frame's GPU time are known.
	void set_renderer_passes(bool measured) { renderer_passes_ = measured; }
	bool get_renderer_passes() const { return renderer_passes_; }
	/// The most seconds one run may take, its start among them, before it is ended as failed.
	void set_time_limit_s(double seconds) { time_limit_s_ = seconds; }
	double get_time_limit_s() const { return time_limit_s_; }

	/// The ids of its conditions, in order: `default` alone where it has none.
	godot::PackedStringArray get_condition_ids() const;
	/// The condition `id`, or null (as for `default` where it has none).
	godot::Ref<GubbinsBenchmarkCondition> find_condition(const godot::String &id) const;
	/// Why it cannot run, a line a fault: no id, no frames, two conditions of one id, a limit of an unknown condition...
	godot::PackedStringArray get_problems() const;
	/// What two reports must share to be compared, as a report writes it.
	godot::Dictionary to_dictionary() const;

private:
	godot::String id_;
	int64_t version_ = 1;
	godot::String scene_;
	godot::Ref<godot::Script> starter_;
	int64_t warm_up_ = DEFAULT_WARM_UP;
	int64_t frames_ = DEFAULT_FRAMES;
	godot::TypedArray<GubbinsBenchmarkCondition> conditions_;
	godot::TypedArray<GubbinsBenchmarkLimit> limits_;
	godot::PackedStringArray figures_;
	int64_t random_seed_ = 1;
	int64_t fixed_fps_ = 0;
	int64_t max_fps_ = 0;
	bool renderer_passes_ = false;
	double time_limit_s_ = 180.0;
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsBenchmarkLimit::Statistic);
