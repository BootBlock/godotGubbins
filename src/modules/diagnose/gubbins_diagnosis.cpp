#include "modules/diagnose/gubbins_diagnosis.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include "core/agent_link.h"
#include "core/changed_signal.h"
#include "core/figures/figure_catalogue.h"
#include "core/figures/frame_reading.h"
#include "core/gubbins_modules.h"
#include "core/logic/headset_state.h"
#include "core/running_tree.h"
#include "core/text.h"
#include "modules/diagnose/rule_packs.h"

namespace gubbins {

namespace {

const char *const SIGNAL_RAISED = "finding_raised";
const char *const SIGNAL_RESOLVED = "finding_resolved";
const char *const SIGNAL_VERIFIED = "finding_verified";
const char *const SIGNAL_COSTS = "costs_changed";
const char *const SIGNAL_FRAME_STATE = "frame_state_changed";
const char *const SIGNAL_PROCESS = "process_frame";

int64_t now_usec() {
	return static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec());
}

/// Whether two costs are the same, an unmeasured one (NAN) the same as another.
bool same_cost(double first, double second) {
	return first == second || (std::isnan(first) && std::isnan(second));
}

/// Whether what the game does now is no measure of it: nobody wears the headset, or an agent changes the game.
bool is_no_measure() {
	return logic::headset_unused() || AgentLink::is_changing();
}

} // namespace

godot::Ref<GubbinsDiagnosis> GubbinsDiagnosis::shared_;
std::vector<GubbinsDiagnosis *> GubbinsDiagnosis::held_;

void GubbinsDiagnosis::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_static_method("GubbinsDiagnosis", D_METHOD("get_shared"), &GubbinsDiagnosis::get_shared);
	ClassDB::bind_method(D_METHOD("acquire"), &GubbinsDiagnosis::acquire);
	ClassDB::bind_method(D_METHOD("release"), &GubbinsDiagnosis::release);
	ClassDB::bind_method(D_METHOD("is_held"), &GubbinsDiagnosis::is_held);
	ClassDB::bind_method(D_METHOD("reload"), &GubbinsDiagnosis::reload);
	ClassDB::bind_method(D_METHOD("evaluate", "now_usec"), &GubbinsDiagnosis::evaluate);
	ClassDB::bind_method(D_METHOD("get_window_count"), &GubbinsDiagnosis::get_window_count);
	ClassDB::bind_method(D_METHOD("get_findings"), &GubbinsDiagnosis::get_findings);
	ClassDB::bind_method(D_METHOD("get_verifying"), &GubbinsDiagnosis::get_verifying);
	ClassDB::bind_method(D_METHOD("get_rule_ids"), &GubbinsDiagnosis::get_rule_ids);
	ClassDB::bind_method(D_METHOD("get_skipped_ids"), &GubbinsDiagnosis::get_skipped_ids);
	ClassDB::bind_method(D_METHOD("get_problems"), &GubbinsDiagnosis::get_problems);
	ClassDB::bind_method(D_METHOD("set_rules", "rules"), &GubbinsDiagnosis::set_rules);
	ClassDB::bind_method(D_METHOD("get_rules"), &GubbinsDiagnosis::get_rules);
	ClassDB::bind_method(D_METHOD("set_metrics", "metrics"), &GubbinsDiagnosis::set_metrics);
	ClassDB::bind_method(D_METHOD("get_metrics"), &GubbinsDiagnosis::get_metrics);
	ClassDB::bind_method(D_METHOD("set_probes", "probes"), &GubbinsDiagnosis::set_probes);
	ClassDB::bind_method(D_METHOD("get_probes"), &GubbinsDiagnosis::get_probes);
	ClassDB::bind_method(D_METHOD("set_verify_source", "source"), &GubbinsDiagnosis::set_verify_source);
	ClassDB::bind_method(D_METHOD("get_verify_source"), &GubbinsDiagnosis::get_verify_source);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "rules", godot::PROPERTY_HINT_ARRAY_TYPE, "GubbinsRule"), "set_rules",
			"get_rules");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "metrics", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsScriptedMetrics",
						 godot::PROPERTY_USAGE_NONE),
			"set_metrics", "get_metrics");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "probes", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsProbes",
						 godot::PROPERTY_USAGE_NONE),
			"set_probes", "get_probes");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "verify_source", godot::PROPERTY_HINT_RESOURCE_TYPE,
						 "GubbinsVerifySource", godot::PROPERTY_USAGE_NONE),
			"set_verify_source", "get_verify_source");

	ADD_SIGNAL(godot::MethodInfo(SIGNAL_RAISED,
			PropertyInfo(Variant::OBJECT, "finding", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsFinding")));
	ADD_SIGNAL(godot::MethodInfo(SIGNAL_RESOLVED,
			PropertyInfo(Variant::OBJECT, "finding", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsFinding")));
	ADD_SIGNAL(godot::MethodInfo(SIGNAL_VERIFIED,
			PropertyInfo(Variant::OBJECT, "finding", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsFinding")));
	ADD_SIGNAL(godot::MethodInfo(SIGNAL_COSTS));
	ADD_SIGNAL(godot::MethodInfo(SIGNAL_FRAME_STATE));
	BIND_CONSTANT(INTERVAL_USEC);
}

GubbinsDiagnosis::~GubbinsDiagnosis() {
	if (holders_.on()) {
		holders_.clear();
		stop();
	}
}

godot::Ref<GubbinsDiagnosis> GubbinsDiagnosis::get_shared() {
	if (shared_.is_null()) {
		shared_.instantiate();
	}
	return shared_;
}

godot::Ref<GubbinsDiagnosis> GubbinsDiagnosis::to_join() {
	const auto live = std::find_if(
			held_.begin(), held_.end(), [](const GubbinsDiagnosis *diagnosis) { return diagnosis->metrics_.is_null() && diagnosis->rules_.is_empty(); });
	return live != held_.end() ? godot::Ref<GubbinsDiagnosis>(*live) : get_shared();
}

void GubbinsDiagnosis::free_shared() {
	shared_.unref();
}

MetricFeed &GubbinsDiagnosis::feed() {
	if (metrics_.is_valid()) {
		return *metrics_.ptr();
	}
	return live_;
}

bool GubbinsDiagnosis::acquire() {
	if (!GubbinsModules::is_active(MODULE)) {
		return false;
	}
	if (holders_.acquire() == logic::ProbeChange::TURNED_ON) {
		start();
	}
	return true;
}

void GubbinsDiagnosis::release() {
	const logic::ProbeChange change = holders_.release();
	ERR_FAIL_COND_MSG(change == logic::ProbeChange::UNBALANCED,
			"GubbinsDiagnosis: release was called more often than acquire.");
	if (change == logic::ProbeChange::TURNED_OFF) {
		stop();
	}
}

void GubbinsDiagnosis::start() {
	ensure_loaded();
	feed().hold(true);
	listen_to_changed(host_, callable_mp(this, &GubbinsDiagnosis::on_host_changed), true);
	if (godot::SceneTree *tree = running_tree()) {
		tree->connect(SIGNAL_PROCESS, callable_mp(this, &GubbinsDiagnosis::on_frame));
		tree_id_ = godot::ObjectID(tree->get_instance_id());
	}
	const int64_t now = now_usec();
	window_start_usec_ = now;
	started_usec_ = now;
	seen_change_steps_ = AgentLink::change_steps();
	judged_.start();
	window_count_ = 0;
	frame_state_ = logic::FrameState::MEASURING;
	// Primed at the start, so the first evaluation is due a whole window later.
	schedule_.reset();
	schedule_.due(now);
	held_.push_back(this);
}

void GubbinsDiagnosis::stop() {
	std::erase(held_, this);
	stopped_usec_ = now_usec();
	if (godot::Object *tree = godot::ObjectDB::get_instance(tree_id_)) {
		tree->disconnect(SIGNAL_PROCESS, callable_mp(this, &GubbinsDiagnosis::on_frame));
	}
	tree_id_ = godot::ObjectID();
	listen_to_changed(host_, callable_mp(this, &GubbinsDiagnosis::on_host_changed), false);
	feed().hold(false);
}

void GubbinsDiagnosis::on_host_changed() {
	stale_ = true;
}

void GubbinsDiagnosis::on_frame() {
	const int64_t now = now_usec();
	ensure_loaded();
	if (!is_no_measure()) {
		// No sample taken now is a measure of the game either.
		feed().tick(now);
	}
	if (schedule_.due(now)) {
		evaluate(now);
	}
}

void GubbinsDiagnosis::ensure_loaded() {
	if (!GubbinsModules::is_active(MODULE)) {
		return;
	}
	if (!loaded_ || stale_ || catalogue_revision_ != figure_catalogue_revision()) {
		reload();
		return;
	}
	// The guidance's verify clauses compile with the rules: a guidebook reloaded, or one installed or gone, reloads.
	const godot::Ref<GubbinsVerifySource> source = serving_verify_source();
	if (source != loaded_verify_source_ || (source.is_valid() && source->get_revision() != verify_revision_)) {
		reload();
	}
}

godot::Ref<GubbinsVerifySource> GubbinsDiagnosis::serving_verify_source() const {
	const godot::Ref<GubbinsVerifySource> source =
			verify_source_.is_valid() ? verify_source_ : GubbinsVerifySource::get_installed();
	return source.is_valid() && source->serves() ? source : godot::Ref<GubbinsVerifySource>();
}

void GubbinsDiagnosis::reload() {
	loaded_ = true;
	stale_ = false;
	catalogue_revision_ = figure_catalogue_revision();
	const bool held = holders_.on();
	// The host whose budgets, labels and changes the rules read, listened to only while held.
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	rebind_changed(host_, host, callable_mp(this, &GubbinsDiagnosis::on_host_changed), held);

	CollectedRules collected;
	if (rules_.is_empty()) {
		collected = collect_rules(configured_packs());
	} else {
		for (int64_t index = 0; index < rules_.size(); ++index) {
			const godot::Ref<GubbinsRule> rule = rules_[index];
			if (rule.is_valid()) {
				collected.rules.push_back(rule);
			}
		}
	}
	problems_ = std::move(collected.problems);
	const diagnose::RuleOverrides overrides = configured_overrides(OVERRIDES_SETTING, problems_);
	std::vector<diagnose::RuleSpec> specs;
	specs.reserve(collected.rules.size());
	for (const godot::Ref<GubbinsRule> &rule : collected.rules) {
		specs.push_back(rule->to_spec());
	}
	// Each rule's guidance's verify clause, where a verify source serves: a rule whose guidance it does not know is
	// reported (the last rule of each id, the one that loads), and loads without one.
	loaded_verify_source_ = serving_verify_source();
	verify_revision_ = loaded_verify_source_.is_valid() ? loaded_verify_source_->get_revision() : 0;
	if (loaded_verify_source_.is_valid()) {
		for (std::size_t index = 0; index < specs.size(); ++index) {
			const godot::StringName guidance_id = collected.rules[index]->get_guidance_id();
			const bool replaced = std::any_of(specs.begin() + static_cast<std::ptrdiff_t>(index) + 1, specs.end(),
					[&specs, index](const diagnose::RuleSpec &later) { return later.id == specs[index].id; });
			if (guidance_id.is_empty() || replaced) {
				continue;
			}
			const GubbinsVerifySource::Clause clause = loaded_verify_source_->verify_clause(guidance_id);
			if (!clause.known) {
				problems_.push_back(diagnose::LoadProblem{ specs[index].id, "guidance_id", 0,
						"names no guidance '" + utf8_of(godot::String(guidance_id)) + "'" });
				continue;
			}
			specs[index].verify = utf8_of(clause.text);
			specs[index].verify_owner = utf8_of(godot::String(guidance_id));
		}
	}

	MetricFeed &metrics = feed();
	metrics.hold(false);
	metrics.clear_slots();
	live_.set_host(host_);
	live_.set_probes(probes_);
	diagnose::RuleEngine loaded;
	loaded.load(specs, overrides, current_environment(collected.rules), metrics, INTERVAL_USEC);
	loaded.carry_from(engine_);

	// Each rule's resource (the last of its id, as the engine keeps the last) and its standing finding, carried over.
	std::vector<godot::Ref<GubbinsRule>> resources(loaded.rule_count());
	std::vector<godot::Ref<GubbinsFinding>> findings(loaded.rule_count());
	std::vector<godot::Ref<GubbinsFinding>> verifying(loaded.rule_count());
	for (std::size_t index = 0; index < loaded.rule_count(); ++index) {
		const godot::String id = string_of(loaded.rule(index).id);
		for (const godot::Ref<GubbinsRule> &rule : collected.rules) {
			if (rule->get_id() == id) {
				resources[index] = rule;
			}
		}
		const std::optional<std::size_t> before = engine_.find(loaded.rule(index).id);
		if (before.has_value() && *before < findings_.size() && loaded.rule(index).sustain.raised()) {
			findings[index] = findings_[*before];
		}
		if (before.has_value() && *before < verifying_.size() && loaded.rule(index).verifying) {
			verifying[index] = verifying_[*before];
		}
	}
	// A standing finding whose rule is gone (removed, turned off, or no longer applying) is resolved, never dropped:
	// a listener that showed it raised is told it no longer stands.
	std::vector<godot::Ref<GubbinsFinding>> dropped;
	for (const godot::Ref<GubbinsFinding> &before : findings_) {
		if (before.is_valid() && std::find(findings.begin(), findings.end(), before) == findings.end()) {
			dropped.push_back(before);
		}
	}
	engine_ = std::move(loaded);
	judged_.load();
	loaded_rules_ = std::move(resources);
	findings_ = std::move(findings);
	verifying_ = std::move(verifying);
	values_.assign(metrics.slot_count(), std::numeric_limits<double>::quiet_NaN());
	problems_.insert(problems_.end(), engine_.problems().begin(), engine_.problems().end());
	for (const diagnose::LoadProblem &problem : problems_) {
		ERR_PRINT("godotGubbins: a rule, an override or a guidance has a fault: " + string_of(problem.message()));
	}
	if (held) {
		metrics.hold(true);
	}
	// At the last evaluation's end: the diagnosis's own clock, a test's or the game's.
	const int64_t resolved_at = window_start_usec_ >= 0 ? window_start_usec_ : now_usec();
	for (const godot::Ref<GubbinsFinding> &finding : dropped) {
		end_finding(finding, resolved_at);
		emit_signal(SIGNAL_RESOLVED, finding);
	}
}

void GubbinsDiagnosis::end_finding(const godot::Ref<GubbinsFinding> &finding, int64_t at_usec) {
	finding->resolve(at_usec);
	ended_.add(finding);
}

void GubbinsDiagnosis::evaluate(int64_t now) {
	if (!GubbinsModules::is_active(MODULE)) {
		return;
	}
	ensure_loaded();
	if (window_start_usec_ < 0) {
		window_start_usec_ = now - INTERVAL_USEC;
	}
	MetricFeed &metrics = feed();
	metrics.read(values_, now);
	// Also where an agent changed the game only for a part of the window.
	const bool was_changed = std::exchange(seen_change_steps_, AgentLink::change_steps()) != AgentLink::change_steps();
	if (is_no_measure() || was_changed) {
		// It raises nothing and resolves nothing. The read above ends the metrics' window too, and the sustain windows begin
		// again, so none of it reaches the first evaluation after.
		engine_.restart_sustains();
		judged_.restart_sustains();
		window_start_usec_ = now;
		return;
	}
	const logic::FrameState frame_before = frame_state_;
	const GubbinsSampler *frames = metrics.sampler();
	frame_state_ = frames != nullptr ? read_frame(*frames, *host_.ptr()).state : logic::FrameState::MEASURING;
	const std::span<const diagnose::RuleEvent> events = engine_.evaluate(values_, window_start_usec_, now);
	judged_.add(now - window_start_usec_);
	window_start_usec_ = now;
	++window_count_;
	// The state changes first, then the signals, so a listener that reloads or lets go finds it whole.
	std::vector<std::pair<const char *, godot::Ref<GubbinsFinding>>> emitted;
	for (const diagnose::RuleEvent &event : events) {
		const diagnose::CompiledRule &rule = engine_.rule(event.rule);
		if (event.change == trigger::FindingChange::RAISED) {
			const godot::Ref<GubbinsRule> &resource = loaded_rules_[event.rule];
			godot::Dictionary evidence;
			const godot::PackedStringArray ids = resource.is_valid() ? resource->get_evidence() : godot::PackedStringArray();
			for (std::size_t slot = 0; slot < rule.evidence_values.size() && static_cast<int64_t>(slot) < ids.size();
					++slot) {
				evidence[ids[static_cast<int64_t>(slot)]] = rule.evidence_values[slot];
			}
			findings_[event.rule] = GubbinsFinding::raised(string_of(rule.id), resource,
					static_cast<GubbinsRule::Severity>(rule.severity), rule.cost_ms, evidence, metrics.verdict(),
					metrics.places(ids), now);
			// Raised again before its fix was verified: the earlier finding is never verified.
			verifying_[event.rule].unref();
			emitted.emplace_back(SIGNAL_RAISED, findings_[event.rule]);
		} else if (event.change == trigger::FindingChange::RESOLVED && findings_[event.rule].is_valid()) {
			end_finding(findings_[event.rule], now);
			emitted.emplace_back(SIGNAL_RESOLVED, findings_[event.rule]);
			if (rule.verifying) {
				verifying_[event.rule] = findings_[event.rule];
			}
			findings_[event.rule].unref();
		} else if (event.change == trigger::FindingChange::VERIFIED && verifying_[event.rule].is_valid()) {
			verifying_[event.rule]->verify(now);
			emitted.emplace_back(SIGNAL_VERIFIED, verifying_[event.rule]);
			verifying_[event.rule].unref();
		}
	}
	// A finding raised in this evaluation already has its cost; one that stood before is told its new one.
	bool costs_changed = false;
	for (std::size_t index = 0; index < findings_.size(); ++index) {
		if (findings_[index].is_valid()) {
			const double cost = engine_.rule(index).cost_ms;
			costs_changed = costs_changed || !same_cost(findings_[index]->get_cost_ms(), cost);
			findings_[index]->set_cost_ms(cost);
		}
	}
	for (const auto &[signal, finding] : emitted) {
		emit_signal(signal, finding);
	}
	if (costs_changed) {
		emit_signal(SIGNAL_COSTS);
	}
	if (frame_state_ != frame_before) {
		emit_signal(SIGNAL_FRAME_STATE);
	}
}

godot::TypedArray<GubbinsFinding> GubbinsDiagnosis::get_findings() const {
	godot::TypedArray<GubbinsFinding> ranked;
	for (const std::size_t index : engine_.ranked()) {
		if (index < findings_.size() && findings_[index].is_valid()) {
			ranked.push_back(findings_[index]);
		}
	}
	return ranked;
}

godot::TypedArray<GubbinsFinding> GubbinsDiagnosis::get_verifying() const {
	godot::TypedArray<GubbinsFinding> watched;
	for (const godot::Ref<GubbinsFinding> &finding : verifying_) {
		if (finding.is_valid()) {
			watched.push_back(finding);
		}
	}
	return watched;
}

godot::PackedStringArray GubbinsDiagnosis::get_rule_ids() {
	ensure_loaded();
	godot::PackedStringArray ids;
	for (std::size_t index = 0; index < engine_.rule_count(); ++index) {
		ids.push_back(string_of(engine_.rule(index).id));
	}
	return ids;
}

godot::PackedStringArray GubbinsDiagnosis::get_skipped_ids() {
	godot::PackedStringArray ids;
	for (const diagnose::SkippedRule &skipped : skipped_rules()) {
		ids.push_back(string_of(skipped.id));
	}
	return ids;
}

const std::vector<diagnose::SkippedRule> &GubbinsDiagnosis::skipped_rules() {
	ensure_loaded();
	return engine_.skipped();
}

std::vector<GubbinsDiagnosis::RuleGap> GubbinsDiagnosis::rule_gaps() {
	ensure_loaded();
	std::vector<RuleGap> gaps;
	gaps.reserve(engine_.rule_count());
	for (std::size_t index = 0; index < engine_.rule_count(); ++index) {
		const diagnose::RuleNeeds needs = engine_.needs(index, values_);
		// A rule whose finding stands has answered.
		RuleGap gap{ engine_.rule(index).id, findings_[index].is_valid() ? 0 : judged_.left_usec(needs, INTERVAL_USEC), {} };
		if (judged_.has_figures()) {
			for (const std::uint32_t slot : needs.unmeasured) {
				gap.unmeasured.push_back(feed().slot_id(slot));
			}
		}
		gaps.push_back(std::move(gap));
	}
	return gaps;
}

godot::PackedStringArray GubbinsDiagnosis::get_problems() {
	ensure_loaded();
	godot::PackedStringArray lines;
	for (const diagnose::LoadProblem &problem : problems_) {
		lines.push_back(string_of(problem.message()));
	}
	return lines;
}

void GubbinsDiagnosis::set_rules(const godot::TypedArray<GubbinsRule> &rules) {
	rules_ = rules;
	stale_ = true;
}

void GubbinsDiagnosis::set_metrics(const godot::Ref<GubbinsScriptedMetrics> &metrics) {
	if (metrics == metrics_) {
		return;
	}
	feed().hold(false);
	metrics_ = metrics;
	stale_ = true;
	if (holders_.on()) {
		reload();
	}
}

void GubbinsDiagnosis::set_verify_source(const godot::Ref<GubbinsVerifySource> &source) {
	verify_source_ = source;
	stale_ = true;
}

void GubbinsDiagnosis::set_probes(const godot::Ref<GubbinsProbes> &probes) {
	ERR_FAIL_COND_MSG(holders_.on(), "GubbinsDiagnosis: set the probes while it is not held.");
	probes_ = probes;
}

} // namespace gubbins
