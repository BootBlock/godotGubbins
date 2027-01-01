#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/gubbins_sampler.h"
#include "core/hitch_marks.h"
#include "core/logic/probe_counts.h"
#include "modules/capture/capture_counters.h"
#include "modules/capture/gubbins_hitch.h"
#include "modules/capture/logic/hitch_log.h"
#include "modules/capture/scope_recorder.h"

namespace gubbins {

/// The hitch recorder: while held it watches every frame for a hitch (a frame far slower than the rolling median, see
/// `capture::HitchDetector`) and keeps each with its context (`GubbinsHitch`): the frames before it, its run, the frames
/// after it, their scopes and counters, and the scene that was current. It keeps the last `gubbins/capture/hitch_keep`
/// hitches, the oldest replaced, and emits `hitch_recorded` as each is recorded (after its post-roll).
///
/// Redline's panel and overlay hold the one the game has (`get_shared`) while they are open, where the Project Setting
/// `gubbins/capture/hitches` is on (the default): with both closed it holds nothing and does nothing. While held it
/// holds the cost scopes' recording (a `capture::ScopeSink`), the sampler and the counters' probes, and its storage,
/// sized from the settings at the first hold, is reused (`capture::HitchLog`). The hitches it keeps stay readable after
/// it is let go. With the capture module off nothing holds it.
class GubbinsHitchRecorder : public godot::RefCounted {
	GDCLASS(GubbinsHitchRecorder, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// What `recent_hitches` counts back over: the last minute.
	static constexpr int64_t RECENT_USEC = 60'000'000;

	/// The one the boards hold.
	static godot::Ref<GubbinsHitchRecorder> get_shared();
	/// Lets the shared one go as the library unloads.
	static void free_shared();

	GubbinsHitchRecorder();
	~GubbinsHitchRecorder() override;

	/// Whether something holds it (a panel or an overlay open).
	bool is_held() const { return holders_.on(); }
	/// Whether its median has a full window, so a frame can be judged a hitch.
	bool is_warmed_up() const;
	/// The hitches it keeps, the oldest first.
	godot::TypedArray<GubbinsHitch> get_hitches();
	/// Forgets every hitch it keeps.
	void clear();

	/// Holds it: false, with nothing held, while Capture is off or `gubbins/capture/hitches` is off.
	bool acquire();
	/// Lets go of a hold `acquire` took; the last lets go of the recording, the sampler and the counters.
	void release();
	/// The hitches recorded in the last minute, or NAN while it is not held (it saw none of that minute).
	double recent_hitches() const;

	/// What a board reaches it through.
	HitchMarks &marks() { return face_; }

private:
	/// Its place among the recording's sinks.
	class Sink : public capture::ScopeSink {
	public:
		explicit Sink(GubbinsHitchRecorder &recorder) : recorder_(&recorder) {}
		void scope_span(const capture::ScopeSpan &span, std::uint8_t thread) override;
		void scope_frame(const logic::FrameParts &frame, const logic::FrameMarks &marks,
				const capture::ScopeTotals &totals) override;

	private:
		GubbinsHitchRecorder *recorder_;
	};

	/// Its face to the boards.
	class Marks : public HitchMarks {
	public:
		explicit Marks(GubbinsHitchRecorder &recorder) : recorder_(&recorder) {}
		bool hold() override { return recorder_->acquire(); }
		void release() override { recorder_->release(); }
		const GubbinsSampler *sampler() const override { return recorder_->sampler_.ptr(); }
		std::span<const std::int64_t> frames() const override { return recorder_->frames_; }
		std::int64_t open_frame() const override { return recorder_->open_frame(); }
		std::size_t most() const override { return recorder_->log_ != nullptr ? recorder_->log_->settings().keep : 0; }
		godot::String tooltip(std::int64_t frame) const override { return recorder_->tooltip_of(frame); }
		double over_ms() const override { return recorder_->log_ != nullptr ? recorder_->log_->over_ms() : 0.0; }
		Note note(std::int64_t frame) const override { return recorder_->note_of(frame); }
		bool is_warmed_up() const override { return recorder_->is_warmed_up(); }
		void add_limit(double limit_ms) override { recorder_->add_limit(limit_ms); }
		void drop_limit(double limit_ms) override { recorder_->drop_limit(limit_ms); }

	private:
		GubbinsHitchRecorder *recorder_;
	};

	/// The settings as the Project Settings hold them now.
	static capture::HitchSettings read_settings();
	/// Announces each hitch recorded since the last time, after the frame that recorded it: never inside the
	/// sampler's own telling of a frame. It makes the `GubbinsHitch` each announcement hands out, and the log's spare
	/// records for the hitches its listeners keep in the next slots to open (`capture::HitchLog::prepare_spares`).
	void announce_recorded();
	void schedule_announcement();
	/// Holds the recording, the sampler and the counters, its log made afresh where the settings changed.
	void start();
	/// Lets them go, recording a hitch still open as it is.
	void stop();
	/// The hitch kept at `index` (oldest first), as a script sees it.
	godot::Ref<GubbinsHitch> hitch_at(std::size_t index) const;
	/// Writes each kept hitch's peak frame into `frames_`, in its room.
	void list_frames();
	/// The hitch kept or open that peaked in `frame`, or null.
	const capture::Hitch *hitch_of(std::int64_t frame) const;
	std::int64_t open_frame() const;
	/// What the marker of the hitch that peaked in `frame` says.
	godot::String tooltip_of(std::int64_t frame) const;
	HitchMarks::Note note_of(std::int64_t frame) const;
	void add_limit(double limit_ms);
	void drop_limit(double limit_ms);
	/// Gives the log the lowest limit there is.
	void apply_limit();
	/// The scene path kept for the hitch `serial`.
	godot::String &scene_of(std::uint64_t serial) { return scenes_[(serial - 1) % scenes_.size()]; }
	const godot::String &scene_of(std::uint64_t serial) const { return scenes_[(serial - 1) % scenes_.size()]; }

	static godot::Ref<GubbinsHitchRecorder> shared_;

	Sink sink_{ *this };
	Marks face_{ *this };
	/// The settings its log was made with, as read.
	capture::HitchSettings settings_;
	std::unique_ptr<capture::HitchLog> log_;
	CaptureCounters counters_;
	godot::Ref<GubbinsSampler> sampler_;
	logic::ProbeCount holders_;
	/// The scene current as each kept hitch began, by its serial.
	std::vector<godot::String> scenes_;
	/// The limits that somebody set, in milliseconds.
	std::vector<double> limits_ms_;
	/// The frames the boards mark, listed again as a hitch is recorded or the hitches are forgotten, in room made once.
	std::vector<std::int64_t> frames_;
	/// The hitches an announcement hands out, gathered before the first signal (nothing else touches it while they are
	/// emitted), in room kept from one announcement to the next.
	std::vector<godot::Ref<GubbinsHitch>> announcing_hitches_;
	/// The serial of the last hitch announced.
	std::uint64_t announced_ = 0;
	bool announcing_ = false;
};

} // namespace gubbins
