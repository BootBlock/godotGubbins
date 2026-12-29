#pragma once

#include <cstdint>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/object_id.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>

#include "core/gubbins_run_stats.h"
#include "core/logic/fixed_ring.h"
#include "core/logic/frame_split.h"
#include "core/logic/frame_totals.h"
#include "core/logic/listener_list.h"
#include "core/logic/part_figures.h"
#include "core/logic/rolling_stats.h"
#include "core/logic/sampled_frames.h"
#include "core/main_loop_hooks.h"

namespace gubbins {

/// A native reader of every frame the sampler times (a capture, the cost scopes' drain): told of each frame as it
/// closes, on the main thread, with the sampler's own record of it, so it never keeps a clock of its own.
class FrameListener {
public:
	virtual ~FrameListener() = default;
	/// The frame just closed: its parts and where they lay in time.
	virtual void frame_timed(const logic::FrameParts &frame, const logic::FrameMarks &marks) = 0;

protected:
	FrameListener() = default;
	FrameListener(const FrameListener &) = default;
	FrameListener &operator=(const FrameListener &) = default;
};

/// The one sampler: times each frame and its parts from the engine's own marks, and keeps for each part a history for
/// a graph and a rolling window for its figures.
///
/// It is reached only through `GubbinsProbes.acquire_sampler`: it connects to the frame signals while at least one
/// holder keeps it, and to nothing otherwise, so a closed consumer leaves no work behind.
///
/// A frame's work is its physics, process and draw together: what the main thread spent on it. The time between
/// frames past that is the main loop waiting for the frame cap, the vertical sync or the display, so the work is what a
/// budget holds and the frame time shows the pace. The engine's own `TIME_PROCESS` monitor is the longest step of the
/// last second, not the frame's, so the sampler never reads it.
class GubbinsSampler : public godot::RefCounted {
	GDCLASS(GubbinsSampler, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// The parts of a frame each figure is read for.
	enum Part {
		PART_FRAME, ///< The whole frame, from one process mark to the next.
		PART_PHYSICS, ///< The frame's physics steps.
		PART_PROCESS, ///< The frame's process step.
		PART_DRAW, ///< The frame's draw.
		PART_WORK, ///< Physics, process and draw together.
		PART_MAX,
	};

	/// The marks of a turn of the main loop, in the order it makes them.
	enum Mark {
		MARK_PHYSICS,
		MARK_PROCESS,
		MARK_PRE_DRAW,
		MARK_POST_DRAW,
		MARK_TURN_END, ///< The end of the turn, drawn or not. It ends the process part where nothing was drawn.
	};

	/// The samples each part's history keeps for a graph, and the frames each rolling window spans.
	static constexpr int64_t HISTORY_FRAMES = logic::SampledFrames::HISTORY_FRAMES;
	static constexpr int64_t WINDOW_FRAMES = logic::SampledFrames::WINDOW_FRAMES;

	GubbinsSampler();
	~GubbinsSampler() override;

	/// Whether it is connected to the frame signals.
	bool is_running() const { return running_; }

	/// Takes one mark at `usec` (a `Time.get_ticks_usec` reading); the signal handlers call it, and a test calls it
	/// with times it chooses.
	void mark(Mark kind, int64_t usec);

	/// How many frames it has timed since it was last cleared.
	int64_t get_frames_timed() const { return frames_timed_; }

	double get_last(Part part) const;
	double get_mean(Part part) const;
	double get_worst(Part part) const;
	double get_percentile(Part part, double share) const;
	double get_low(Part part, double share) const;
	/// The part's history, oldest first; a new array each call, so a reader calls it at its own rate.
	godot::PackedFloat32Array get_history(Part part) const;

	/// Adds every measured frame's `part` to `run` until it is detached (a benchmark, a fly-through, a runtime guard).
	void attach_run(Part part, const godot::Ref<GubbinsRunStats> &run);
	void detach_run(const godot::Ref<GubbinsRunStats> &run);

	/// Tells `listener` of every frame timed until it is removed, after the sampler's own figures take the frame. Each
	/// listener is added once; one may be added or removed while the listeners are being told (by a listener itself),
	/// and one removed then is never told again.
	void add_frame_listener(FrameListener *listener);
	void remove_frame_listener(FrameListener *listener);

	/// Forgets every frame timed so far; the sampler goes on.
	void clear();

	/// The figure of `part` in `frame` (a frame's parts, or their means over a span): the one map from a part to its
	/// figure, which the sampler and every reader of its totals share.
	static double part_of(const logic::FrameParts &frame, Part part);

	/// Native readers, without a call through the binding.
	const logic::RollingStats &rolling(Part part) const { return figures(part).rolling; }
	const logic::FixedRing &history(Part part) const { return figures(part).history; }
	const logic::FrameParts &last() const { return frames_.last(); }
	/// The number of the frame timed last, from 1: it counts every frame since the sampler was made and is never cleared.
	std::int64_t frame_number() const { return frames_.number(); }
	/// Whether the last frame is a measure of the game: one drawn while a headset is not in use is timed, numbered and kept
	/// on the graph, and left out of every figure, total and run.
	bool last_measured() const { return frames_.last_measured(); }
	/// The running totals of the measured frames since it was made (never cleared), from which a reader takes the means of
	/// the frames since a mark of its own (`logic::FrameTotals::means_since`).
	const logic::FrameTotals &totals() const { return frames_.totals(); }

private:
	friend class GubbinsProbes;

	/// Connects to the frame signals of the running scene tree, or does nothing when there is none.
	void start();
	/// Disconnects, and forgets the frame in flight.
	void stop();

	void on_physics();
	void on_process();
	void on_pre_draw();
	void on_post_draw();
	void tell_listeners();

	const logic::PartFigures &figures(Part part) const { return frames_.figures(static_cast<logic::SampledPart>(part)); }

	/// Hears of the end of each turn. A member, and no second base class: with two bases, the engine cannot tell that two
	/// callables of one method are the same, so a signal could not be disconnected.
	class TurnEnd : public TurnListener {
	public:
		explicit TurnEnd(GubbinsSampler &sampler) : sampler_(sampler) {}
		void turn_ended() override;

	private:
		GubbinsSampler &sampler_;
	};

	struct AttachedRun {
		Part part;
		godot::Ref<GubbinsRunStats> run;
	};

	TurnEnd turn_end_{ *this };
	logic::SampledFrames frames_;
	std::vector<AttachedRun> runs_;
	logic::ListenerList<FrameListener> listeners_;
	// The tree it is connected to, by id, so a tree freed first is never touched.
	godot::ObjectID tree_id_;
	bool running_ = false;
	int64_t frames_timed_ = 0;
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsSampler::Part);
VARIANT_ENUM_CAST(gubbins::GubbinsSampler::Mark);
