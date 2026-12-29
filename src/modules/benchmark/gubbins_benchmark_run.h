#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/figures/figure_hold.h"
#include "core/gubbins_sampler.h"
#include "modules/benchmark/gubbins_benchmark.h"
#include "modules/benchmark/logic/figure_samples.h"
#include "modules/benchmark/logic/frame_gate.h"
#include "modules/benchmark/logic/judgement.h"
#include "modules/benchmark/logic/message_list.h"
#include "modules/benchmark/logic/pace_watch.h"
#include "modules/capture/logic/hitch_detector.h"
#include "modules/capture/scope_recorder.h"
#include "modules/gpu_passes/gubbins_gpu_pass_result.h"
#include "modules/gpu_passes/gubbins_gpu_pass_run.h"

namespace gubbins {

/// One run of a benchmark under one condition, in the running game: it reads every frame of its length after the
/// warm-up, then emits `finished` with what it measured, a `Dictionary` that `GubbinsBenchmarkReport.add_run` takes.
///
/// The figures: the frame and its parts (`frame`, `work`, `physics`, `process`, `draw`), each cost scope
/// (`scope.<name>`, `scope.<name>.calls`), `hitches`, the benchmark's own `figures`, each GPU pass
/// (`gpu_pass.<path>`, `gpu_renderer_pass.<path>`) and the GPU's frame (`gpu_frame`), and what the game adds itself
/// (`host.<id>`, by `add_sample`). A figure that cannot be read says why, and never reads 0.
///
/// It also gives the errors and warnings that the game prints (`messages`). It holds what it reads only while it records,
/// and the messages from `listen`. Every call is the main thread's.
class GubbinsBenchmarkRun : public godot::RefCounted {
	GDCLASS(GubbinsBenchmarkRun, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	~GubbinsBenchmarkRun() override;

	/// Keeps the errors and warnings of the game from now on, for a caller that loads the work before it records.
	/// `record` does it too.
	void listen();
	/// Starts it: true when it records. False, with an error, for a benchmark at fault or a condition it does not have,
	/// and false with the module off or while it records already.
	bool record(const godot::Ref<GubbinsBenchmark> &benchmark, const godot::String &condition);
	/// Ends it now; `finished` still comes, later in the frame, and each figure says that frames are missing.
	void stop();
	bool is_recording() const { return recording_; }

	/// Adds a value of the game's own to the figure `host.<id>`, in `unit` ("ms", "bytes", "percent" or "count"): one a
	/// frame, or as many as the game has. Left out while it does not measure (the warm-up among them). A comparison takes a
	/// higher value for a loss, unless `higher_is_worse` is false.
	void add_sample(const godot::String &id, double value, const godot::String &unit, bool higher_is_worse);

	/// What the game says of its settings (the quality preset, say): written into the run, and compared with a
	/// baseline's.
	void set_host_settings(const godot::Dictionary &settings) { host_settings_ = settings; }
	godot::Dictionary get_host_settings() const { return host_settings_; }

	/// Native: lets every run that records go, with no signal; the module calls it as the library unloads.
	static void drop_all();

private:
	using Table = benchmark::SampleTable;
	using Samples = benchmark::FigureSamples;

	/// Its place among the cost scopes' sinks, or the sampler's listeners where the capture module is off.
	class Listener : public capture::ScopeSink, public FrameListener {
	public:
		explicit Listener(GubbinsBenchmarkRun &run) : run_(&run) {}
		void scope_span(const capture::ScopeSpan & /*span*/, std::uint8_t /*thread*/) override {}
		void scope_frame(const logic::FrameParts &frame, const logic::FrameMarks & /*marks*/,
				const capture::ScopeTotals &totals) override {
			run_->take(frame, &totals);
		}
		void frame_timed(const logic::FrameParts &frame, const logic::FrameMarks & /*marks*/) override {
			run_->take(frame, nullptr);
		}

	private:
		GubbinsBenchmarkRun *run_;
	};

	struct ScopeRow {
		Samples *ms = nullptr;
		Samples *calls = nullptr;
	};
	struct FigureRow {
		Figure figure;
		Samples *samples = nullptr;
	};

	/// The frames it leaves out: one or more, so that it knows when its first measured frame begins.
	int64_t warm_up() const;
	void hold_figures();
	void release_holds();
	void take(const logic::FrameParts &frame, const capture::ScopeTotals *totals);
	void take_scopes(const capture::ScopeTotals &totals, bool measuring);
	/// Lets the messages of the game go.
	void stop_listening();
	/// Ends it with the frames it holds; the GPU's run gives `reason` where that is not `REASON_AVAILABLE`.
	void end(GubbinsGpuPassResult::Reason reason);
	void gpu_finished(const godot::Ref<GubbinsGpuPassResult> &result);
	/// Notes whether something held back the frame that took `frame`.
	void watch_pace(const logic::FrameParts &frame);
	/// Gives each time that holds a pause no value.
	void judge_pace();
	void add_gpu(const GubbinsGpuPassResult &result);
	void finish_later();
	static void finish_deferred(uint64_t run_id);
	void finish();
	godot::Dictionary to_dictionary() const;
	godot::Dictionary messages_now() const;

	Listener listener_{ *this };
	bool recording_ = false;
	bool holding_ = false;
	bool listening_ = false;
	bool frames_done_ = false;
	/// Which frames it measures, and which it leaves out.
	benchmark::FrameGate gate_;
	/// Whether its frames come from the cost scopes, rather than from the sampler alone.
	bool on_scopes_ = false;
	/// Why a run that ended early did.
	std::string_view short_reason_ = benchmark::REASON_FRAMES_MISSING;
	int64_t hitches_ = 0;
	benchmark::PaceWatch pace_;
	/// The refresh interval of the screen, or 0 where the frame does not wait for one.
	double refresh_ms_ = 0.0;
	/// The errors and warnings of the game, while it listens and after.
	std::shared_ptr<benchmark::MessageList> messages_ = std::make_shared<benchmark::MessageList>();

	godot::Ref<GubbinsBenchmark> benchmark_;
	godot::String condition_;
	godot::Dictionary host_settings_;
	godot::Dictionary unmeasured_;

	Table table_;
	std::array<Samples *, GubbinsSampler::PART_MAX> parts_{};
	std::array<ScopeRow, capture::SCOPE_IDS> scopes_{};
	std::vector<FigureRow> figures_;
	FigureHold hold_;
	godot::Ref<GubbinsSampler> sampler_;
	capture::HitchDetector hitch_detector_{ capture::HitchThresholds() };
	godot::Ref<GubbinsGpuPassRun> gpu_run_;
	godot::Ref<GubbinsGpuPassResult> gpu_result_;
};

} // namespace gubbins
