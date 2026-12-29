#include "modules/benchmark/gubbins_benchmark_run.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/display_settings.h"
#include "core/gubbins_host.h"
#include "core/gubbins_modules.h"
#include "core/logic/frame_cap.h"
#include "core/platform/unseen_process.h"
#include "core/project_setting.h"
#include "core/run_environment.h"
#include "core/text.h"
#include "core/variant_number.h"
#include "modules/benchmark/benchmark_report_form.h"
#include "modules/benchmark/benchmark_settings.h"
#include "modules/benchmark/logic/judgement.h"
#include "modules/benchmark/run_log.h"
#include "modules/capture/capture_settings.h"

namespace gubbins {

namespace {

const char *const SIGNAL_FINISHED = "finished";

/// The runs that record, kept so that a script may await one it does not hold.
std::vector<godot::Ref<GubbinsBenchmarkRun>> &kept_runs() {
	static std::vector<godot::Ref<GubbinsBenchmarkRun>> runs;
	return runs;
}

constexpr std::array<const char *, GubbinsSampler::PART_MAX> PART_IDS{ "frame", "physics", "process", "draw", "work" };

const char *unit_name(logic::ValueUnit unit) {
	switch (unit) {
		case logic::ValueUnit::MILLISECONDS:
			return "ms";
		case logic::ValueUnit::BYTES:
			return "bytes";
		case logic::ValueUnit::PERCENT:
			return "percent";
		case logic::ValueUnit::COUNT:
			return "count";
		case logic::ValueUnit::NONE:
		case logic::ValueUnit::FRAMES_PER_SECOND:
			break;
	}
	return "number";
}

/// Whether the run reads the figure `id` itself, frame by frame, so that a benchmark that lists it does not add the
/// catalogue's rolling mean under the same id.
bool reads_itself(std::string_view id) {
	return id == "hitches" || std::find(PART_IDS.begin(), PART_IDS.end(), id) != PART_IDS.end() || in_family(id, "scope") || in_family(id, "gpu_pass") || in_family(id, "gpu_renderer_pass");
}

/// `value` to a ten-thousandth, which is finer than any clock here: a float's own digits would double a report's size.
double rounded(double value) {
	return std::round(value * 10'000.0) / 10'000.0;
}

/// A short mark of `name` that tells two machines' parts apart and names neither.
godot::String fingerprint(const godot::String &name) {
	constexpr int64_t DIGITS = 12;
	return name.strip_edges().is_empty() ? godot::String() : name.sha256_text().left(DIGITS);
}

godot::Dictionary machine_now() {
	godot::OS *os = godot::OS::get_singleton();
	godot::Dictionary machine;
	machine["graphics_adapter"] = fingerprint(godot::RenderingServer::get_singleton()->get_video_adapter_name());
	machine["graphics_driver"] = fingerprint(godot::String(" ").join(os->get_video_adapter_driver_info()));
	machine["processor"] = fingerprint(os->get_processor_name());
	return machine;
}

godot::Dictionary settings_now() {
	godot::Dictionary settings;
	write_display_settings(settings);
	godot::DisplayServer *display = godot::DisplayServer::get_singleton();
	settings["display"] = display->get_name();
	settings["screen_refresh_rate"] = rounded(display->screen_get_refresh_rate());
	settings["screen_scale"] = rounded(display->screen_get_scale());
	// A window that a screen shows costs what the desktop makes of it, too.
	settings["window_shown"] = display->get_name() != "headless" && !unseen_process::is_unseen();
	settings["frame_cap_ms"] = rounded(GubbinsHost::get_installed()->frame_cap_ms());
	settings["debug_build"] = godot::OS::get_singleton()->is_debug_build();
	return settings;
}

} // namespace

void GubbinsBenchmarkRun::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("listen"), &GubbinsBenchmarkRun::listen);
	ClassDB::bind_method(D_METHOD("record", "benchmark", "condition"), &GubbinsBenchmarkRun::record,
			DEFVAL(GubbinsBenchmark::ONLY_CONDITION));
	ClassDB::bind_method(D_METHOD("stop"), &GubbinsBenchmarkRun::stop);
	ClassDB::bind_method(D_METHOD("is_recording"), &GubbinsBenchmarkRun::is_recording);
	ClassDB::bind_method(D_METHOD("add_sample", "id", "value", "unit", "higher_is_worse"), &GubbinsBenchmarkRun::add_sample,
			DEFVAL("ms"), DEFVAL(true));
	ClassDB::bind_method(D_METHOD("set_host_settings", "settings"), &GubbinsBenchmarkRun::set_host_settings);
	ClassDB::bind_method(D_METHOD("get_host_settings"), &GubbinsBenchmarkRun::get_host_settings);
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "host_settings"), "set_host_settings", "get_host_settings");
	ADD_SIGNAL(godot::MethodInfo(SIGNAL_FINISHED, PropertyInfo(Variant::DICTIONARY, "run")));
}

GubbinsBenchmarkRun::~GubbinsBenchmarkRun() {
	release_holds();
	stop_listening();
}

void GubbinsBenchmarkRun::listen() {
	if (!listening_ && GubbinsModules::is_active(BENCHMARK_MODULE)) {
		listening_ = true;
		// The messages of an earlier run went into its report.
		messages_ = std::make_shared<benchmark::MessageList>();
		RunLog::add(messages_);
	}
}

void GubbinsBenchmarkRun::stop_listening() {
	if (listening_) {
		listening_ = false;
		RunLog::remove(messages_);
	}
}

bool GubbinsBenchmarkRun::record(const godot::Ref<GubbinsBenchmark> &benchmark, const godot::String &condition) {
	ERR_FAIL_COND_V_MSG(benchmark.is_null(), false, "GubbinsBenchmarkRun: record needs a benchmark.");
	const godot::PackedStringArray problems = benchmark->get_problems();
	ERR_FAIL_COND_V_MSG(!problems.is_empty(), false, "GubbinsBenchmarkRun: " + godot::String(" ").join(problems));
	ERR_FAIL_COND_V_MSG(!benchmark->get_condition_ids().has(condition), false,
			godot::vformat("GubbinsBenchmarkRun: the benchmark has no condition %s.", condition));
	if (recording_ || !GubbinsModules::is_active(BENCHMARK_MODULE)) {
		return false;
	}
	benchmark_ = benchmark;
	condition_ = condition;
	table_ = Table(static_cast<std::size_t>(benchmark->get_frames()));
	hitches_ = 0;
	pace_ = benchmark::PaceWatch();
	// Not asked in every frame: the system answers it slowly.
	refresh_ms_ = logic::caps_in_force(0, [] {
		return static_cast<double>(godot::DisplayServer::get_singleton()->screen_get_refresh_rate());
	}).screen_ms;
	frames_done_ = false;
	short_reason_ = benchmark::REASON_FRAMES_MISSING;
	unmeasured_ = godot::Dictionary();
	gpu_result_.unref();
	recording_ = true;
	listen();
	messages_->open_frame(0);
	kept_runs().emplace_back(this);
	hold_figures();
	gpu_run_.instantiate();
	gpu_run_->connect(SIGNAL_FINISHED, callable_mp(this, &GubbinsBenchmarkRun::gpu_finished));
	gpu_run_->record(benchmark->get_frames(), warm_up());
	return true;
}

int64_t GubbinsBenchmarkRun::warm_up() const {
	return std::max<int64_t>(benchmark_->get_warm_up(), 1);
}

void GubbinsBenchmarkRun::hold_figures() {
	for (std::size_t part = 0; part < parts_.size(); ++part) {
		parts_[part] = &table_.figure(PART_IDS[part], "ms");
	}
	scopes_.fill({});
	figures_.clear();
	hitch_detector_ = capture::HitchDetector(
			{ read_setting<double>(HITCH_FACTOR_SETTING, DEFAULT_HITCH_FACTOR),
					read_setting<double>(HITCH_MIN_MS_SETTING, DEFAULT_HITCH_MIN_MS) });
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	hold_.begin();
	for (const godot::String &id : benchmark_->get_figures()) {
		const std::string key = utf8_of(id);
		if (reads_itself(key)) {
			continue;
		}
		const std::optional<Figure> figure = resolve_figure(key, *host.ptr());
		if (!figure.has_value() || figure->kind != FigureKind::VALUE) {
			const std::string_view module = figure_missing_module(key);
			table_.figure(key, "number").reason = module.empty() ? "unknown_figure" : "module_off";
			continue;
		}
		hold_.need(*figure, *host.ptr());
		Samples &samples = table_.figure(key, unit_name(figure->unit));
		samples.higher_is_worse = figure->higher_is_worse;
		figures_.push_back({ *figure, &samples });
	}
	hold_.hold(main_viewport());
	// Held in both cases: it says whether a frame is a measure of the game.
	sampler_ = GubbinsProbes::get_shared()->acquire_sampler();
	capture::ScopeRecorder *const recorder = capture::ScopeRecorder::get();
	on_scopes_ = recorder != nullptr;
	if (on_scopes_) {
		recorder->acquire();
		recorder->add_sink(&listener_);
	} else {
		unmeasured_["scope"] = "module_off";
		sampler_->add_frame_listener(&listener_);
	}
	gate_ = benchmark::FrameGate(warm_up(), on_scopes_ ? recorder->dropped_spans() : 0);
	holding_ = true;
}

void GubbinsBenchmarkRun::release_holds() {
	if (!holding_) {
		return;
	}
	holding_ = false;
	if (!on_scopes_) {
		sampler_->remove_frame_listener(&listener_);
	} else if (capture::ScopeRecorder *recorder = capture::ScopeRecorder::get()) {
		recorder->remove_sink(&listener_);
		if (gate_.spans_lost()) {
			unmeasured_["scope"] = "spans_dropped";
			for (const ScopeRow &row : scopes_) {
				if (row.ms != nullptr) {
					row.ms->reason = "spans_dropped";
					row.calls->reason = "spans_dropped";
				}
			}
		}
		recorder->release();
	}
	sampler_.unref();
	GubbinsProbes::get_shared()->release_sampler();
	hold_.release();
}

void GubbinsBenchmarkRun::take(const logic::FrameParts &frame, const capture::ScopeTotals *totals) {
	if (frames_done_) {
		return;
	}
	const auto now = static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec());
	const benchmark::FrameGate::Frame place = gate_.take(
			sampler_->last_measured(), now, totals != nullptr ? capture::ScopeRecorder::get()->dropped_spans() : 0);
	if (place == benchmark::FrameGate::Frame::GIVE_UP) {
		short_reason_ = benchmark::REASON_HEADSET_UNUSED;
		end(GubbinsGpuPassResult::REASON_HEADSET_UNUSED);
		return;
	}
	if (place == benchmark::FrameGate::Frame::LEFT_OUT) {
		messages_->leave_frame_out();
		return;
	}
	const bool hitch = hitch_detector_.judge(frame);
	const bool measuring = place == benchmark::FrameGate::Frame::MEASURED;
	if (totals != nullptr) {
		take_scopes(*totals, measuring);
	}
	if (!measuring) {
		if (!gate_.warming_up()) {
			messages_->open_frame(1);
		}
		return;
	}
	watch_pace(frame);
	hitches_ += hitch ? 1 : 0;
	for (std::size_t part = 0; part < parts_.size(); ++part) {
		table_.write(*parts_[part],
				static_cast<float>(GubbinsSampler::part_of(frame, static_cast<GubbinsSampler::Part>(part))));
	}
	// The sources first, so that a feed that reads their rows reads this frame's.
	for (const godot::Ref<GubbinsSource> &source : hold_.sources()) {
		source->poll(now);
	}
	const FigureContext context = hold_.context();
	if (!context.feeds.empty()) {
		const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
		for (const std::unique_ptr<FigureFeed> &feed : context.feeds) {
			feed->sample(now, context, *host.ptr());
		}
	}
	for (const FigureRow &row : figures_) {
		table_.write(*row.samples, static_cast<float>(read_figure(row.figure, context)));
	}
	table_.close_frame();
	messages_->open_frame(table_.full() ? 0 : static_cast<int64_t>(table_.closed()) + 1);
	if (table_.full()) {
		frames_done_ = true;
		finish_later();
	}
}

void GubbinsBenchmarkRun::watch_pace(const logic::FrameParts &frame) {
	constexpr double USEC_PER_MSEC = 1000.0;
	godot::OS *os = godot::OS::get_singleton();
	godot::DisplayServer *display = godot::DisplayServer::get_singleton();
	const bool drawn = display->window_can_draw();
	const auto cap_of = [](int64_t fps) { return logic::caps_in_force(static_cast<int>(fps), [] { return 0.0; }).fps_cap_ms; };
	const double cap_ms = cap_of(godot::Engine::get_singleton()->get_max_fps());
	const double asked_ms = cap_of(benchmark_->get_max_fps());
	// The engine takes the longer of the two (`OS::add_frame_delay`). A cap that the benchmark asked for is no fault.
	const double pause_ms =
			drawn && !os->is_in_low_processor_usage_mode() ? 0.0 : static_cast<double>(os->get_low_processor_usage_mode_sleep_usec()) / USEC_PER_MSEC;
	const double hold_ms = std::max(pause_ms, cap_ms);
	bool synced = false;
	// A cap that was asked for and is as long as the refresh holds the frame first: 59.94 Hz is 60 here.
	constexpr double LONGER = 1.01;
	if (drawn && refresh_ms_ > asked_ms * LONGER) {
		const godot::DisplayServer::VSyncMode mode = display->window_get_vsync_mode();
		// The adaptive sync lets a frame go that is late.
		synced = mode == godot::DisplayServer::VSYNC_ENABLED ||
				(mode == godot::DisplayServer::VSYNC_ADAPTIVE && frame.frame_ms <= refresh_ms_);
	}
	pace_.take(frame.frame_ms, frame.work_ms, { hold_ms > asked_ms ? hold_ms : 0.0, drawn && asked_ms <= 0.0 ? refresh_ms_ : 0.0, synced });
}

void GubbinsBenchmarkRun::judge_pace() {
	if (!table_.full() || !pace_.frame_held()) {
		return;
	}
	parts_[GubbinsSampler::PART_FRAME]->reason = benchmark::REASON_PACED;
	if (pace_.work_held()) {
		parts_[GubbinsSampler::PART_WORK]->reason = benchmark::REASON_PACED;
		parts_[GubbinsSampler::PART_DRAW]->reason = benchmark::REASON_PACED;
	}
	for (const FigureRow &row : figures_) {
		if (row.figure.is_frame_time()) {
			row.samples->reason = benchmark::REASON_PACED;
		}
	}
}

void GubbinsBenchmarkRun::take_scopes(const capture::ScopeTotals &totals, bool measuring) {
	for (const capture::ScopeId id : totals.touched()) {
		ScopeRow &row = scopes_[id];
		// Made in the warm-up for every scope that runs in it, so that the frames measured allocate nothing for one.
		if (row.ms == nullptr) {
			const std::string name = "scope." + utf8_of(capture::ScopeRecorder::get()->name_of(id));
			row.ms = &table_.figure(name, "ms");
			row.calls = &table_.figure(name + ".calls", "count");
		}
		if (measuring) {
			table_.write(*row.ms, static_cast<float>(totals.ms(id)));
			table_.write(*row.calls, static_cast<float>(totals.calls(id)));
		}
	}
}

void GubbinsBenchmarkRun::add_sample(
		const godot::String &id, double value, const godot::String &unit, bool higher_is_worse) {
	if (!recording_ || frames_done_ || gate_.warming_up() || logic::headset_unused()) {
		return;
	}
	std::string_view known = "number";
	for (const std::string_view name : { "ms", "bytes", "percent", "count" }) {
		known = utf8_of(unit) == name ? name : known;
	}
	Samples &samples = table_.figure("host." + utf8_of(id), known);
	samples.per_frame = false;
	samples.higher_is_worse = higher_is_worse;
	samples.samples.push_back(static_cast<float>(value));
}

void GubbinsBenchmarkRun::stop() {
	if (recording_) {
		end(GubbinsGpuPassResult::REASON_AVAILABLE);
	}
}

void GubbinsBenchmarkRun::end(GubbinsGpuPassResult::Reason reason) {
	frames_done_ = true;
	if (gpu_run_.is_valid()) {
		gpu_run_->give_up(reason);
	}
	finish_later();
}

void GubbinsBenchmarkRun::gpu_finished(const godot::Ref<GubbinsGpuPassResult> &result) {
	gpu_result_ = result;
	gpu_run_.unref();
	finish_later();
}

void GubbinsBenchmarkRun::finish_later() {
	// After the frame: the scopes and the sampler are never let go inside their own telling of it.
	callable_mp_static(&GubbinsBenchmarkRun::finish_deferred).bind(get_instance_id()).call_deferred();
}

void GubbinsBenchmarkRun::finish_deferred(uint64_t run_id) {
	auto *run = godot::Object::cast_to<GubbinsBenchmarkRun>(godot::ObjectDB::get_instance(run_id));
	if (run != nullptr && run->recording_) {
		run->finish();
	}
}

void GubbinsBenchmarkRun::finish() {
	if (frames_done_) {
		release_holds();
	}
	if (!frames_done_ || gpu_result_.is_null()) {
		return;
	}
	// Held past the end of its place among the kept runs, which may be the last hold on it.
	const godot::Ref<GubbinsBenchmarkRun> self(this);
	std::erase(kept_runs(), self);
	recording_ = false;
	Samples &hitches = table_.figure("hitches", "count");
	hitches.per_frame = false;
	hitches.samples.push_back(static_cast<float>(hitches_));
	if (!table_.full()) {
		hitches.reason = short_reason_;
		if (!unmeasured_.has("scope")) {
			unmeasured_["scope"] = string_of(short_reason_);
		}
	} else if (benchmark_->get_warm_up() < static_cast<int64_t>(capture::HitchDetector::WINDOW_FRAMES)) {
		// No frame is judged before the detector has its window.
		hitches.reason = "warm_up_too_short";
	}
	judge_pace();
	add_gpu(*gpu_result_.ptr());
	table_.finish(short_reason_);
	const godot::Dictionary run = to_dictionary();
	table_ = Table();
	gpu_result_.unref();
	benchmark_.unref();
	stop_listening();
	emit_signal(SIGNAL_FINISHED, run);
}

void GubbinsBenchmarkRun::add_gpu(const GubbinsGpuPassResult &result) {
	const godot::Dictionary fields = result.to_dictionary();
	const godot::Dictionary renderer = fields["renderer_passes"];
	const bool short_run = result.get_frame_count() < benchmark_->get_frames();
	// The GPU's frames come later than the run's own, so its run may end for a reason that the frames never met.
	const std::string_view gave_up = result.gave_up_for();
	const std::string_view short_reason = gave_up.empty() ? short_reason_ : gave_up;
	if (!result.is_available()) {
		unmeasured_["gpu_pass"] = fields["reason"];
	}
	if (!static_cast<bool>(renderer["available"])) {
		unmeasured_["gpu_renderer_pass"] = renderer["reason"];
		unmeasured_["gpu_frame"] = renderer["reason"];
	}
	if (short_run) {
		for (const char *family : { "gpu_pass", "gpu_renderer_pass", "gpu_frame" }) {
			if (!unmeasured_.has(family)) {
				unmeasured_[family] = string_of(short_reason);
			}
		}
	}
	const auto add = [&](const std::string &id, const godot::Array &samples, const godot::String &states) {
		Samples &figure = table_.figure(id, "ms");
		figure.per_frame = false;
		for (int64_t index = 0; index < samples.size(); ++index) {
			const bool absent = index < states.length() && states[index] == U'a';
			// A pass that did not run in a frame cost that frame nothing; one whose time is not known is not 0.
			figure.samples.push_back(absent ? 0.0f : static_cast<float>(number_or_nan(samples[index])));
		}
		if (short_run) {
			figure.reason = short_reason;
		}
	};
	if (fields["frame"].get_type() == godot::Variant::DICTIONARY) {
		add("gpu_frame", static_cast<godot::Dictionary>(fields["frame"])["samples_ms"], godot::String());
	}
	const godot::Array passes = fields["passes"];
	for (int64_t index = 0; index < passes.size(); ++index) {
		const godot::Dictionary pass = passes[index];
		const std::string family = static_cast<bool>(pass["renderer"]) ? "gpu_renderer_pass." : "gpu_pass.";
		add(family + utf8_of(pass["path"]), pass["samples_ms"], pass["states"]);
	}
}

godot::Dictionary GubbinsBenchmarkRun::messages_now() const {
	const benchmark::MessageList::Found found = messages_->found();
	godot::Array kept;
	for (const benchmark::RunMessage &message : found.kept) {
		godot::Dictionary entry;
		entry["kind"] = logic::log_kind_name(message.kind);
		entry["text"] = string_of(message.text);
		entry["file"] = string_of(message.file);
		entry["line"] = message.line;
		entry["function"] = string_of(message.function);
		entry["times"] = message.times;
		entry["frame"] = message.frame > 0 ? godot::Variant(message.frame) : godot::Variant();
		kept.push_back(entry);
	}
	godot::Dictionary messages;
	messages["kept"] = kept;
	messages["not_kept"] = found.not_kept;
	messages["work_failed"] = found.work_failed;
	return messages;
}

godot::Dictionary GubbinsBenchmarkRun::to_dictionary() const {
	godot::Dictionary run;
	run["format"] = benchmark_form::RUN_FORMAT;
	run["version"] = benchmark_form::VERSION;
	run["benchmark"] = benchmark_->to_dictionary();
	run["condition"] = condition_;
	const godot::Ref<GubbinsBenchmarkCondition> condition = benchmark_->find_condition(condition_);
	run["options"] = condition.is_valid() ? condition->get_options().duplicate(true) : godot::Dictionary();
	run["engine_arguments"] = condition.is_valid() ? condition->get_engine_arguments() : godot::PackedStringArray();
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	run["environment"] = RunEnvironment::gather(*host.ptr()).to_dictionary();
	run["machine"] = machine_now();
	run["settings"] = settings_now();
	run["host_settings"] = host_settings_.duplicate(true);
	run["frames_measured"] = static_cast<int64_t>(table_.closed());
	run["gpu_frames_missed"] = gpu_result_->get_missed_frames();
	run["unmeasured"] = unmeasured_;
	run["messages"] = messages_now();
	godot::Dictionary figures;
	for (const auto &[id, figure] : table_.figures()) {
		godot::Dictionary entry;
		entry["unit"] = string_of(figure.unit);
		entry["higher_is_worse"] = figure.higher_is_worse;
		entry["reason"] = figure.reason.empty() ? godot::Variant() : godot::Variant(string_of(figure.reason));
		godot::Array samples;
		samples.resize(static_cast<int64_t>(figure.samples.size()));
		for (std::size_t index = 0; index < figure.samples.size(); ++index) {
			if (std::isfinite(figure.samples[index])) {
				samples[static_cast<int64_t>(index)] = rounded(figure.samples[index]);
			}
		}
		if (figure.reason.empty()) {
			const auto values = benchmark::statistics_of(figure.samples);
			godot::Dictionary statistics;
			for (std::size_t index = 0; index < values.size(); ++index) {
				statistics[string_of(benchmark::RUN_STATISTIC_NAMES[index])] = rounded(values[index]);
			}
			entry["statistics"] = statistics;
		}
		entry["samples"] = samples;
		figures[string_of(id)] = entry;
	}
	run["figures"] = figures;
	return run;
}

void GubbinsBenchmarkRun::drop_all() {
	kept_runs().clear();
}

} // namespace gubbins
