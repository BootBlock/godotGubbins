#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/object_id.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/gubbins_host.h"
#include "core/gubbins_probes.h"
#include "core/logic/frame_state.h"
#include "core/logic/probe_counts.h"
#include "core/logic/rate_clock.h"
#include "modules/diagnose/ended_findings.h"
#include "modules/diagnose/gubbins_finding.h"
#include "modules/diagnose/gubbins_rule.h"
#include "modules/diagnose/gubbins_scripted_metrics.h"
#include "modules/diagnose/logic/judged_time.h"
#include "modules/diagnose/gubbins_verify_source.h"
#include "modules/diagnose/live_metrics.h"
#include "modules/diagnose/logic/rule_engine.h"

namespace gubbins {

/// The rules engine at work on the running game: it loads the rules that apply (the core pack, the project's packs of
/// `gubbins/rules/packs`, with the overrides of `gubbins/rules/overrides`, filtered by renderer, platform and engine
/// version), compiles each trigger and cost once, and, while held, evaluates every rule once a diagnose window
/// (`INTERVAL_USEC`) over the window's metrics. A finding is raised when its rule's trigger has held for its sustain
/// window and resolved when it has not held for as long; each is emitted (`finding_raised`, `finding_resolved`) and the
/// standing ones are ranked by what they cost (`get_findings`), kept current each evaluation (`costs_changed` says
/// when a standing finding's cost changed, so a view re-ranks only then). Where its rule's guidance has a verify
/// clause (from the guide module's guidebook, or its own `verify_source`), a resolved finding is watched until the
/// clause has held for its sustain window, then verified (`finding_verified`); raised again first, the old finding is
/// never verified.
///
/// It is held like a probe (`acquire`, `release`): the first holder starts it and the last stops it. Unheld, or with the
/// diagnose module off, it does nothing at all: no frame signal, no probe, no source shown. Held, it connects to the
/// scene tree's process frame and holds only what its rules' metrics need.
///
/// A test or a tool gives it `rules` of its own in place of the packs, and `metrics` (a `GubbinsScriptedMetrics`) in
/// place of the live ones, and calls `evaluate` with times of its own.
class GubbinsDiagnosis : public godot::RefCounted {
	GDCLASS(GubbinsDiagnosis, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// The module whose switch turns every diagnosis off.
	static constexpr const char *MODULE = "diagnose";
	/// The diagnose window: the span each evaluation covers, in microseconds.
	static constexpr int64_t INTERVAL_USEC = 1'000'000;

	~GubbinsDiagnosis() override;

	/// The one diagnosis that every view and tool without a diagnosis of its own holds, so that they share its work and
	/// its findings. Made when it is first asked for.
	static godot::Ref<GubbinsDiagnosis> get_shared();
	/// Native: the diagnosis of the running game that a tool joins, so that it makes no second one: the first that
	/// somebody holds and that judges the game itself by the rules of the project, else the shared one.
	static godot::Ref<GubbinsDiagnosis> to_join();
	static void free_shared();

	/// Holds it working: the first holder starts it. False (and nothing done) while the diagnose module is off.
	bool acquire();
	/// Lets go of it; the last holder stops it, leaving no work behind.
	void release();
	/// Whether a holder keeps it working.
	bool is_held() const { return holders_.on(); }
	/// Native: how many holders it has.
	int64_t holder_count() const { return holders_.count(); }

	/// Loads and compiles the rules again now (it loads them itself before its first evaluation, and again when the
	/// figure catalogue (its sources and families), its host, or its own `rules` or `metrics` change). A standing
	/// finding of a rule that is still loaded stands on; one whose rule is gone or now left out is resolved
	/// (`finding_resolved`), at the end of the last evaluation.
	void reload();
	/// Evaluates every rule over the window from the last evaluation to `now_usec` (a `Time.get_ticks_usec` reading,
	/// or a test's own time), raising and resolving findings. Does nothing while the module is off.
	void evaluate(int64_t now_usec);

	/// How many windows it has evaluated since it was last started. A frame longer than a window makes one window of it,
	/// so on a busy machine there are fewer of them than seconds.
	int64_t get_window_count() const { return window_count_; }

	/// Native: when it was last started and stopped (`Time.get_ticks_usec`), or -1 before it ever was.
	int64_t get_started_usec() const { return started_usec_; }
	int64_t get_stopped_usec() const { return stopped_usec_; }

	/// Native: what keeps each loaded rule from an answer, by its id: how much longer it must watch, and the figures that
	/// had no value in the last window.
	struct RuleGap {
		std::string id;
		int64_t left_usec = 0;
		std::vector<std::string> unmeasured;
	};
	std::vector<RuleGap> rule_gaps();
	/// Native: the sampler of the frames while a rule reads them, else null.
	const GubbinsSampler *sampler() { return feed().sampler(); }
	/// Native: the state of the frame at the last evaluation, by the rule that Redline's overview has too. It stays
	/// `MEASURING` while no rule reads the frames. `frame_state_changed` tells of another one.
	logic::FrameState frame_state() const { return frame_state_; }
	/// Native: the rules left out, and whether each is off or does not apply here.
	const std::vector<diagnose::SkippedRule> &skipped_rules();
	/// Native: the last findings that ended.
	const EndedFindings &ended() const { return ended_; }

	/// The standing findings, costliest first.
	godot::TypedArray<GubbinsFinding> get_findings() const;
	/// The resolved findings whose verify clause is watched, in their rules' order.
	godot::TypedArray<GubbinsFinding> get_verifying() const;
	/// The ids of the rules loaded, in their order. Like the two below, it loads the rules first if they are not loaded
	/// or are out of date (while the module runs).
	godot::PackedStringArray get_rule_ids();
	/// The ids of the rules left out as off or not applying here.
	godot::PackedStringArray get_skipped_ids();
	/// Each fault of the last load, one line each: the rule's id, the field, the column and the reason.
	godot::PackedStringArray get_problems();

	/// The rules it loads in place of the packs (none: the packs).
	void set_rules(const godot::TypedArray<GubbinsRule> &rules);
	godot::TypedArray<GubbinsRule> get_rules() const { return rules_; }
	/// The metrics it reads in place of the live ones (null: the live ones).
	void set_metrics(const godot::Ref<GubbinsScriptedMetrics> &metrics);
	godot::Ref<GubbinsScriptedMetrics> get_metrics() const { return metrics_; }
	/// The probes the live metrics hold through: the game's shared set unless a test gives its own.
	void set_probes(const godot::Ref<GubbinsProbes> &probes);
	godot::Ref<GubbinsProbes> get_probes() const { return probes_; }
	/// Where it finds each rule's verify clause (null: the one the guide module installs while it runs, if any).
	void set_verify_source(const godot::Ref<GubbinsVerifySource> &source);
	godot::Ref<GubbinsVerifySource> get_verify_source() const { return verify_source_; }

private:
	/// The verify source in force: its own, else the installed one, while it serves.
	godot::Ref<GubbinsVerifySource> serving_verify_source() const;
	MetricFeed &feed();
	void ensure_loaded();
	void start();
	void stop();
	void on_frame();
	void on_host_changed();
	/// Marks `finding` as resolved at `at_usec`, and keeps it among the ended ones.
	void end_finding(const godot::Ref<GubbinsFinding> &finding, int64_t at_usec);

	static godot::Ref<GubbinsDiagnosis> shared_;
	/// Every diagnosis that is held now, in the order in which they started.
	static std::vector<GubbinsDiagnosis *> held_;

	godot::TypedArray<GubbinsRule> rules_;
	godot::Ref<GubbinsScriptedMetrics> metrics_;
	godot::Ref<GubbinsProbes> probes_;
	godot::Ref<GubbinsVerifySource> verify_source_;
	/// The verify source the rules were last loaded with, and its revision then.
	godot::Ref<GubbinsVerifySource> loaded_verify_source_;
	int64_t verify_revision_ = 0;
	godot::Ref<GubbinsHost> host_;
	LiveMetrics live_;
	diagnose::RuleEngine engine_;
	/// Each loaded rule's resource and its standing finding (null while none), in the engine's order.
	std::vector<godot::Ref<GubbinsRule>> loaded_rules_;
	std::vector<godot::Ref<GubbinsFinding>> findings_;
	/// Each loaded rule's resolved finding whose verify clause is watched (null while none), in the engine's order.
	std::vector<godot::Ref<GubbinsFinding>> verifying_;
	std::vector<diagnose::LoadProblem> problems_;
	/// One value a metric slot, written each evaluation in place.
	std::vector<double> values_;
	logic::ProbeCount holders_;
	godot::ObjectID tree_id_;
	int64_t window_start_usec_ = -1;
	/// `AgentLink::change_steps` at the last evaluation.
	int64_t seen_change_steps_ = 0;
	int64_t window_count_ = 0;
	logic::FrameState frame_state_ = logic::FrameState::MEASURING;
	int64_t started_usec_ = -1;
	int64_t stopped_usec_ = -1;
	diagnose::JudgedTime judged_;
	EndedFindings ended_;
	/// When an evaluation is due while held: once a diagnose window, primed as it starts.
	logic::RateClock schedule_{ INTERVAL_USEC };
	int64_t catalogue_revision_ = -1;
	bool loaded_ = false;
	bool stale_ = true;
};

} // namespace gubbins
