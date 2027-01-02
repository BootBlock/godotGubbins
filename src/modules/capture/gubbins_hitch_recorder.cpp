#include "modules/capture/gubbins_hitch_recorder.h"

#include <algorithm>
#include <limits>

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/gubbins_host.h"
#include "core/gubbins_modules.h"
#include "core/gubbins_probes.h"
#include "core/project_setting.h"
#include "core/running_tree.h"
#include "core/text.h"
#include "modules/capture/capture_settings.h"

namespace gubbins {

namespace {

const char *const SIGNAL_HITCH_RECORDED = "hitch_recorded";
/// The places a marker's tooltip writes a hitch's times with.
constexpr int TOOLTIP_PLACES = 1;

/// The `res://` path of the scene the game shows now, or empty.
godot::String current_scene_path() {
	const godot::SceneTree *tree = running_tree();
	const godot::Node *scene = tree != nullptr ? tree->get_current_scene() : nullptr;
	return scene != nullptr ? scene->get_scene_file_path() : godot::String();
}

} // namespace

godot::Ref<GubbinsHitchRecorder> GubbinsHitchRecorder::shared_;

void GubbinsHitchRecorder::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_static_method("GubbinsHitchRecorder", D_METHOD("get_shared"), &GubbinsHitchRecorder::get_shared);
	ClassDB::bind_method(D_METHOD("is_held"), &GubbinsHitchRecorder::is_held);
	ClassDB::bind_method(D_METHOD("is_warmed_up"), &GubbinsHitchRecorder::is_warmed_up);
	ClassDB::bind_method(D_METHOD("get_hitches"), &GubbinsHitchRecorder::get_hitches);
	ClassDB::bind_method(D_METHOD("clear"), &GubbinsHitchRecorder::clear);
	ADD_SIGNAL(godot::MethodInfo(SIGNAL_HITCH_RECORDED,
			PropertyInfo(Variant::OBJECT, "hitch", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsHitch")));
}

godot::Ref<GubbinsHitchRecorder> GubbinsHitchRecorder::get_shared() {
	if (shared_.is_null()) {
		shared_.instantiate();
	}
	return shared_;
}

void GubbinsHitchRecorder::free_shared() {
	shared_.unref();
}

GubbinsHitchRecorder::GubbinsHitchRecorder() = default;

GubbinsHitchRecorder::~GubbinsHitchRecorder() {
	if (holders_.on()) {
		holders_.clear();
		stop();
	}
}

capture::HitchSettings GubbinsHitchRecorder::read_settings() {
	capture::HitchSettings settings;
	settings.thresholds.factor = read_setting(HITCH_FACTOR_SETTING, DEFAULT_HITCH_FACTOR);
	settings.thresholds.min_ms = read_setting(HITCH_MIN_MS_SETTING, DEFAULT_HITCH_MIN_MS);
	settings.pre_roll = read_count_setting(HITCH_PRE_ROLL_SETTING, DEFAULT_HITCH_PRE_ROLL);
	settings.post_roll = read_count_setting(HITCH_POST_ROLL_SETTING, DEFAULT_HITCH_POST_ROLL);
	settings.max_spans = read_count_setting(HITCH_MAX_SPANS_SETTING, DEFAULT_HITCH_MAX_SPANS);
	settings.keep = read_count_setting(HITCH_KEEP_SETTING, DEFAULT_HITCH_KEEP);
	settings.counters = CaptureCounters::IDS.size();
	return settings;
}

bool GubbinsHitchRecorder::is_warmed_up() const {
	return holders_.on() && log_ != nullptr && log_->warmed_up();
}

bool GubbinsHitchRecorder::acquire() {
	if (!GubbinsModules::is_active(CAPTURE_MODULE) || capture::ScopeRecorder::get() == nullptr ||
			!read_setting(HITCHES_SETTING, DEFAULT_HITCHES)) {
		return false;
	}
	if (holders_.acquire() == logic::ProbeChange::TURNED_ON) {
		start();
	}
	return true;
}

void GubbinsHitchRecorder::release() {
	const logic::ProbeChange change = holders_.release();
	ERR_FAIL_COND_MSG(change == logic::ProbeChange::UNBALANCED,
			"godotGubbins: the hitch recorder was released more often than it was held.");
	if (change == logic::ProbeChange::TURNED_OFF) {
		stop();
	}
}

void GubbinsHitchRecorder::start() {
	const capture::HitchSettings settings = read_settings();
	if (log_ == nullptr || !(settings == settings_)) {
		// Its storage is made once for the settings, and reused at every later hold while they stand.
		log_ = std::make_unique<capture::HitchLog>(settings);
		settings_ = settings;
		scenes_.assign(log_->settings().keep, godot::String());
		frames_.clear();
		frames_.reserve(log_->settings().keep);
		apply_limit();
		announced_ = 0;
	}
	sampler_ = GubbinsProbes::get_shared()->acquire_sampler();
	counters_.hold();
	capture::ScopeRecorder *recorder = capture::ScopeRecorder::get();
	recorder->acquire();
	recorder->add_sink(&sink_);
}

void GubbinsHitchRecorder::stop() {
	if (capture::ScopeRecorder *recorder = capture::ScopeRecorder::get()) {
		recorder->remove_sink(&sink_);
		recorder->release();
	}
	counters_.release();
	if (sampler_.is_valid()) {
		sampler_.unref();
		GubbinsProbes::get_shared()->release_sampler();
	}
	if (log_->restart()) {
		schedule_announcement();
	}
}

void GubbinsHitchRecorder::Sink::scope_span(const capture::ScopeSpan &span, std::uint8_t thread) {
	recorder_->log_->add_span(span, thread);
}

void GubbinsHitchRecorder::Sink::scope_frame(
		const logic::FrameParts &frame, const logic::FrameMarks &marks, const capture::ScopeTotals &totals) {
	GubbinsHitchRecorder &owner = *recorder_;
	// The sampler tells its listeners after it counts the frame, so its count is this frame's number.
	const capture::HitchLog::Closed closed = owner.log_->add_frame(
			frame, marks, owner.counters_.read(), totals, owner.sampler_->frame_number(), owner.sampler_->last_measured());
	if (closed.opened) {
		owner.scene_of(owner.log_->opened()) = current_scene_path();
	}
	if (closed.recorded) {
		owner.schedule_announcement();
	}
}

void GubbinsHitchRecorder::schedule_announcement() {
	if (!announcing_) {
		announcing_ = true;
		callable_mp(this, &GubbinsHitchRecorder::announce_recorded).call_deferred();
	}
}

void GubbinsHitchRecorder::announce_recorded() {
	announcing_ = false;
	if (log_ == nullptr) {
		return;
	}
	// The state first, then the signals, so a listener that reads or clears the hitches finds them whole. The room is
	// made once for the hitches kept (again only where the settings keep more).
	announcing_hitches_.reserve(log_->count());
	for (std::size_t index = 0; index < log_->count(); ++index) {
		if (log_->at(index).summary.serial > announced_) {
			announcing_hitches_.push_back(hitch_at(index));
		}
	}
	announced_ = log_->recorded();
	list_frames();
	for (const godot::Ref<GubbinsHitch> &hitch : announcing_hitches_) {
		emit_signal(SIGNAL_HITCH_RECORDED, hitch);
	}
	announcing_hitches_.clear();
	// Once the listeners have had them: a spare only for each hitch one of them kept in the next slots to open. After
	// every frame that records a hitch, as the log's bound on its spares asks.
	log_->prepare_spares();
}

godot::Ref<GubbinsHitch> GubbinsHitchRecorder::hitch_at(std::size_t index) const {
	const capture::Hitch &hitch = log_->at(index);
	return godot::Ref<GubbinsHitch>(memnew(GubbinsHitch(hitch, scene_of(hitch.summary.serial))));
}

void GubbinsHitchRecorder::list_frames() {
	frames_.clear();
	for (std::size_t index = 0; index < log_->count(); ++index) {
		frames_.push_back(log_->at(index).summary.frame_number);
	}
}

const capture::Hitch *GubbinsHitchRecorder::hitch_of(std::int64_t frame) const {
	if (log_ == nullptr) {
		return nullptr;
	}
	for (std::size_t index = 0; index < log_->count(); ++index) {
		if (log_->at(index).summary.frame_number == frame) {
			return &log_->at(index);
		}
	}
	const capture::Hitch *open = log_->unfinished();
	return open != nullptr && open->summary.frame_number == frame ? open : nullptr;
}

std::int64_t GubbinsHitchRecorder::open_frame() const {
	const capture::Hitch *open = log_ != nullptr ? log_->unfinished() : nullptr;
	return open != nullptr ? open->summary.frame_number : -1;
}

godot::String GubbinsHitchRecorder::tooltip_of(std::int64_t frame) const {
	const capture::Hitch *hitch = hitch_of(frame);
	if (hitch == nullptr) {
		return godot::String();
	}
	const capture::HitchSummary &summary = hitch->summary;
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	const capture::ScopeRecorder *recorder = capture::ScopeRecorder::get();
	const capture::CapturedFrame &peak = hitch->record->frames()[summary.peak];
	const godot::String scope = summary.top_scope_count > 0 && recorder != nullptr ?
			godot::String(recorder->name_of(summary.top_scopes[0].id)) :
			host->translate("none");
	return host->translate_filled(
			"Hitch: {frame}, against a median of {median}. In none of its parts: {rest}. Largest part: {part}. Top scope: {scope}.",
			{ { "frame", time_text(peak.parts.frame_ms, TOOLTIP_PLACES) },
					{ "median", value_text(summary.median_frame_ms, logic::ValueUnit::MILLISECONDS, TOOLTIP_PLACES) },
					{ "rest", time_text(std::max(0.0, peak.parts.frame_ms - peak.parts.work_ms), TOOLTIP_PLACES) },
					{ "part", host->translate(capture::hitch_part_name(capture::largest_part(peak.parts))) },
					{ "scope", scope } });
}

HitchMarks::Note GubbinsHitchRecorder::note_of(std::int64_t frame) const {
	const capture::Hitch *hitch = hitch_of(frame);
	if (hitch == nullptr) {
		return {};
	}
	const capture::HitchSummary &summary = hitch->summary;
	const capture::ScopeRecorder *recorder = capture::ScopeRecorder::get();
	const capture::CapturedFrame &peak = hitch->record->frames()[summary.peak];
	return { peak.parts.frame_ms, capture::hitch_part_name(capture::largest_part(peak.parts)),
		summary.median_frame_ms > 0.0 && capture::is_hitch(peak.parts.frame_ms, summary.median_frame_ms, log_->settings().thresholds),
		summary.top_scope_count > 0 && recorder != nullptr ? godot::String(recorder->name_of(summary.top_scopes[0].id)) : godot::String(),
		peak.marks.start_usec };
}

void GubbinsHitchRecorder::add_limit(double limit_ms) {
	if (limit_ms > 0.0) {
		limits_ms_.push_back(limit_ms);
		apply_limit();
	}
}

void GubbinsHitchRecorder::drop_limit(double limit_ms) {
	if (const auto found = std::find(limits_ms_.begin(), limits_ms_.end(), limit_ms); found != limits_ms_.end()) {
		limits_ms_.erase(found);
		apply_limit();
	}
}

void GubbinsHitchRecorder::apply_limit() {
	if (log_ != nullptr) {
		log_->set_limit_ms(limits_ms_.empty() ? 0.0 : *std::min_element(limits_ms_.begin(), limits_ms_.end()));
	}
}

godot::TypedArray<GubbinsHitch> GubbinsHitchRecorder::get_hitches() {
	godot::TypedArray<GubbinsHitch> hitches;
	if (log_ != nullptr) {
		for (std::size_t index = 0; index < log_->count(); ++index) {
			hitches.push_back(hitch_at(index));
		}
		// The array holds every hitch here, but only the next slots to open are prepared for: at most the log's bound.
		log_->prepare_spares();
	}
	return hitches;
}

void GubbinsHitchRecorder::clear() {
	if (log_ == nullptr) {
		return;
	}
	log_->clear();
	announced_ = log_->recorded();
	list_frames();
}

double GubbinsHitchRecorder::recent_hitches() const {
	if (!holders_.on() || log_ == nullptr) {
		return std::numeric_limits<double>::quiet_NaN();
	}
	const auto now = static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec());
	return static_cast<double>(log_->recorded_since(now - RECENT_USEC));
}

} // namespace gubbins
