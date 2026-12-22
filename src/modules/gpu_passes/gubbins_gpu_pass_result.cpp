#include "modules/gpu_passes/gubbins_gpu_pass_result.h"

#include <cmath>
#include <optional>
#include <string>
#include <utility>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/class_db.hpp>

#include "core/gubbins_host.h"
#include "core/project_setting.h"
#include "core/run_environment.h"
#include "core/running_tree.h"
#include "core/text.h"
#include "modules/gpu_passes/gpu_passes_settings.h"

namespace gubbins {

namespace {

using gpu_passes::PassId;
using gpu_passes::PassSample;
using gpu_passes::SampleState;

/// The form of the JSON, moved whenever a field changes its meaning or goes.
constexpr int FORMAT_VERSION = 1;

/// A reason as the JSON names it, and the text a player reads.
struct ReasonText {
	const char *name;
	const char *text;
};

ReasonText text_of(GubbinsGpuPassResult::Reason reason) {
	switch (reason) {
		case GubbinsGpuPassResult::REASON_MODULE_OFF:
			return { "module_off", "The GPU passes module is off." };
		case GubbinsGpuPassResult::REASON_NO_RENDERING_DEVICE:
			return { "no_rendering_device",
				"This renderer gives no GPU timestamps. Use the Forward+ or the Mobile renderer in a window." };
		case GubbinsGpuPassResult::REASON_NO_FRAMES:
			return { "no_frames", "The run ended before it measured a frame." };
		case GubbinsGpuPassResult::REASON_NO_RENDERER_MARKS:
			return { "no_renderer_marks",
				"The renderer did not mark its own passes. Start the game with --gpu-profile, or run it with the "
				"debugger." };
		case GubbinsGpuPassResult::REASON_MARKS_LOST:
			return { "timestamps_lost",
				"The game reads data back from the GPU in every frame, which drops the frame's timestamps. Stop that "
				"while you measure." };
		case GubbinsGpuPassResult::REASON_HEADSET_UNUSED:
			return { "headset_unused", "Nobody used the headset while the run waited. Put it on, and record again." };
		case GubbinsGpuPassResult::REASON_AVAILABLE:
			break;
	}
	return { "", "" };
}

godot::String translated(GubbinsGpuPassResult::Reason reason) {
	const char *const text = text_of(reason).text;
	return *text == '\0' ? godot::String() : GubbinsHost::get_installed()->translate(text);
}

/// Writes whether a part has a value, and why not.
void write_reason(godot::Dictionary &fields, GubbinsGpuPassResult::Reason reason) {
	const bool available = reason == GubbinsGpuPassResult::REASON_AVAILABLE;
	fields["available"] = available;
	fields["reason"] = available ? godot::Variant() : godot::Variant(text_of(reason).name);
	fields["reason_text"] = available ? godot::Variant() : godot::Variant(translated(reason));
}

void write_stats(godot::Dictionary &fields, const logic::RunStats &stats) {
	const bool any = stats.count() > 0;
	const auto figure = [any](double ms) { return any ? godot::Variant(ms) : godot::Variant(); };
	fields["median_ms"] = figure(stats.percentile(0.50));
	fields["p95_ms"] = figure(stats.percentile(0.95));
	fields["p99_ms"] = figure(stats.percentile(0.99));
	fields["worst_ms"] = figure(stats.worst());
	fields["mean_ms"] = figure(stats.mean());
}

/// The settings a GPU time depends on, as they are now.
godot::Dictionary settings_now(const gpu_passes::PassGrammar &grammar) {
	godot::Dictionary settings;
	settings["max_fps"] = godot::Engine::get_singleton()->get_max_fps();
	settings["vsync_mode"] = static_cast<int64_t>(godot::DisplayServer::get_singleton()->window_get_vsync_mode());
	if (const godot::SceneTree *tree = running_tree()) {
		const godot::Window *root = tree->get_root();
		settings["window_width"] = root->get_size().x;
		settings["window_height"] = root->get_size().y;
		settings["scaling_3d_mode"] = static_cast<int64_t>(root->get_scaling_3d_mode());
		settings["scaling_3d_scale"] = root->get_scaling_3d_scale();
		settings["msaa_3d"] = static_cast<int64_t>(root->get_msaa_3d());
		settings["screen_space_aa"] = static_cast<int64_t>(root->get_screen_space_aa());
		settings["use_taa"] = root->is_using_taa();
	}
	settings["begin_suffix"] = string_of(grammar.begin);
	settings["end_suffix"] = string_of(grammar.end);
	settings["separators"] = string_of(grammar.separators);
	settings["prefix"] = string_of(grammar.prefix);
	return settings;
}

} // namespace

void GubbinsGpuPassResult::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("is_available"), &GubbinsGpuPassResult::is_available);
	ClassDB::bind_method(D_METHOD("get_reason_code"), &GubbinsGpuPassResult::get_reason_code);
	ClassDB::bind_method(D_METHOD("get_reason"), &GubbinsGpuPassResult::get_reason);
	ClassDB::bind_method(D_METHOD("has_renderer_passes"), &GubbinsGpuPassResult::has_renderer_passes);
	ClassDB::bind_method(D_METHOD("get_frame_count"), &GubbinsGpuPassResult::get_frame_count);
	ClassDB::bind_method(D_METHOD("get_missed_frames"), &GubbinsGpuPassResult::get_missed_frames);
	ClassDB::bind_method(D_METHOD("get_passes"), &GubbinsGpuPassResult::get_passes);
	ClassDB::bind_method(D_METHOD("to_dictionary"), &GubbinsGpuPassResult::to_dictionary);
	ClassDB::bind_method(D_METHOD("to_json"), &GubbinsGpuPassResult::to_json);
	BIND_ENUM_CONSTANT(REASON_AVAILABLE);
	BIND_ENUM_CONSTANT(REASON_MODULE_OFF);
	BIND_ENUM_CONSTANT(REASON_NO_RENDERING_DEVICE);
	BIND_ENUM_CONSTANT(REASON_NO_FRAMES);
	BIND_ENUM_CONSTANT(REASON_NO_RENDERER_MARKS);
	BIND_ENUM_CONSTANT(REASON_MARKS_LOST);
	BIND_ENUM_CONSTANT(REASON_HEADSET_UNUSED);
}

godot::Ref<GubbinsGpuPassResult> GubbinsGpuPassResult::make(Measured measured) {
	godot::Ref<GubbinsGpuPassResult> result;
	result.instantiate();
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	result->environment_ = RunEnvironment::gather(*host.ptr()).to_dictionary();
	result->settings_ = settings_now(measured.grammar);
	result->measured_ = std::move(measured);
	return result;
}

GubbinsGpuPassResult::Reason GubbinsGpuPassResult::reason() const {
	if (measured_.reason != REASON_AVAILABLE) {
		return measured_.reason;
	}
	return measured_.run.frames() > 0 ? REASON_AVAILABLE : REASON_NO_FRAMES;
}

godot::String GubbinsGpuPassResult::get_reason() const {
	return translated(reason());
}

godot::Dictionary GubbinsGpuPassResult::pass_entry(PassId pass) const {
	const gpu_passes::PassRun &run = measured_.run;
	const bool renderer = measured_.table.passes()[pass].renderer;
	godot::Array samples;
	godot::Array own_samples;
	std::string states;
	samples.resize(static_cast<int64_t>(run.frames()));
	own_samples.resize(renderer ? samples.size() : 0);
	states.reserve(run.frames());
	for (std::size_t index = 0; index < run.frames(); ++index) {
		const PassSample sample = run.sample(pass, index);
		const auto place = static_cast<int64_t>(index);
		const bool known = sample.state == SampleState::KNOWN;
		states.push_back(known ? 'k' : (sample.state == SampleState::UNKNOWN ? 'u' : 'a'));
		if (known) {
			samples[place] = sample.ms;
		}
		if (renderer && known && !std::isnan(sample.own_ms)) {
			own_samples[place] = sample.own_ms;
		}
	}
	godot::Dictionary entry;
	entry["path"] = string_of(measured_.table.path_of(pass));
	entry["renderer"] = renderer;
	entry["known"] = static_cast<int64_t>(run.count(pass, SampleState::KNOWN));
	entry["unknown"] = static_cast<int64_t>(run.count(pass, SampleState::UNKNOWN));
	entry["absent"] = static_cast<int64_t>(run.count(pass, SampleState::ABSENT));
	write_stats(entry, run.stats(pass));
	const std::optional<double> share = run.share(pass);
	entry["share"] = share.has_value() ? godot::Variant(*share) : godot::Variant();
	entry["samples_ms"] = samples;
	entry["states"] = string_of(states);
	if (renderer) {
		entry["own_samples_ms"] = own_samples;
	}
	return entry;
}

godot::Array GubbinsGpuPassResult::get_passes() const {
	godot::Array passes;
	for (PassId pass = 0; pass < measured_.run.passes(); ++pass) {
		// A pass of the warm-up alone is none of the run's.
		if (measured_.run.count(pass, SampleState::ABSENT) < measured_.run.frames()) {
			passes.push_back(pass_entry(pass));
		}
	}
	return passes;
}

godot::Dictionary GubbinsGpuPassResult::to_dictionary() const {
	const gpu_passes::PassRun &run = measured_.run;
	godot::Dictionary result;
	result["format"] = "gubbins_gpu_passes";
	result["version"] = FORMAT_VERSION;
	write_reason(result, reason());
	result["environment"] = environment_.duplicate();
	result["settings"] = settings_.duplicate();
	result["conditions"] = measured_.conditions.duplicate(true);

	godot::Dictionary frames;
	frames["asked"] = static_cast<int64_t>(run.wanted());
	frames["warm_up"] = measured_.warm_up;
	frames["recorded"] = get_frame_count();
	frames["missed"] = get_missed_frames();
	frames["stopped_early"] = measured_.stopped;
	result["frames"] = frames;

	godot::Dictionary marks;
	marks["most_in_a_frame"] = static_cast<int64_t>(run.most_marks());
	marks["limit"] = read_setting<int64_t>(MAX_TIMESTAMPS_SETTING, DEFAULT_MAX_TIMESTAMPS);
	result["marks"] = marks;

	// The renderer's passes, and the frame from its first mark to its last, which only the renderer's marks span.
	godot::Dictionary renderer;
	const Reason why = is_available() && !has_renderer_passes() ? REASON_NO_RENDERER_MARKS : reason();
	write_reason(renderer, why);
	result["renderer_passes"] = renderer;
	godot::Variant whole;
	if (why == REASON_AVAILABLE) {
		godot::Dictionary frame;
		write_stats(frame, run.frame_stats());
		godot::Array samples;
		for (const float ms : run.frame_samples()) {
			samples.push_back(std::isnan(ms) ? godot::Variant() : godot::Variant(ms));
		}
		frame["samples_ms"] = samples;
		whole = frame;
	}
	result["frame"] = whole;
	result["passes"] = get_passes();
	return result;
}

godot::String GubbinsGpuPassResult::to_json() const {
	return godot::JSON::stringify(to_dictionary(), "\t", false);
}

} // namespace gubbins
