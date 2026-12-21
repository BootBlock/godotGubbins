#include "modules/advisor/gubbins_advisor.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/gubbins_host.h"
#include "core/gubbins_modules.h"
#include "core/load_resource.h"
#include "core/running_tree.h"
#include "core/text.h"
#include "core/variant_number.h"
#include "modules/advisor/advisor_settings.h"
#include "modules/advisor/gubbins_rewrite_evidence.h"
#include "modules/advisor/gubbins_rewrite_prompt_builder.h"
#include "modules/advisor/gubbins_static_read.h"
#include "modules/advisor/sentence_text.h"

namespace gubbins {

namespace {

const char *const SIGNAL_RAISED = "finding_raised";
const char *const SIGNAL_RESOLVED = "finding_resolved";
const char *const SIGNAL_PROCESS = "process_frame";

/// Any cost scope's figure, to ask whether the module that measures them runs.
constexpr std::string_view ANY_SCOPE_FIGURE = "scope.any";

/// The areas of the shipped rules that name a step of the frame; a finding of another area takes any scope.
constexpr std::string_view PROCESS_AREA = "cpu";
constexpr std::string_view PHYSICS_AREA = "physics";

constexpr const char *CAPTURE_OFF =
		"The hot paths cannot be measured: the module {module} is off, and it measures the cost scopes.";
constexpr const char *NO_SOURCE = "The scripts have no source here, as in an exported game. Run the project from the "
								  "editor to get advice.";
constexpr const char *NO_SCOPE = "No cost scope covers a hot path. Put GubbinsScope.begin and GubbinsScope.end around "
								 "the work that may be slow.";
constexpr const char *NOTHING_RAN =
		"No cost scope that this finding can be about ran on the main thread while the hot paths were measured. Put "
		"GubbinsScope.begin and GubbinsScope.end around the work that may be slow.";

/// The most lines of a hot path's source that an advice keeps for its prompt; what is past them is in the project.
constexpr std::uint32_t MAX_SOURCE_LINES = 120;

int64_t now_usec() {
	return static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec());
}

/// Whether a finding of `area` can be about work that `candidate` times.
bool can_be_behind(const HotPathCandidate &candidate, std::string_view area) {
	if (area == PROCESS_AREA) {
		return candidate.in_process_step;
	}
	return area != PHYSICS_AREA || candidate.in_physics_step;
}

std::string area_of(const GubbinsFinding &finding) {
	const godot::Ref<GubbinsRule> rule = finding.get_rule();
	return rule.is_valid() ? utf8_of(godot::String(rule->get_area())) : std::string();
}

/// Reads the hot path that `reading` names from the script at `path`: its lines, its marks and what they call unread,
/// from `read`, and its text from `source`, which `read` is the reading of. False, with nothing changed, where the
/// script does not begin a scope of that name.
bool read_path(HotPathReading &reading, const std::string &path, const std::string &source,
		const advisor::StaticRead &read) {
	const std::span<const advisor::ScopeSite> scopes = read.scopes();
	const auto site = std::find_if(scopes.begin(), scopes.end(),
			[&reading](const advisor::ScopeSite &scope) { return scope.name == reading.name; });
	if (site == scopes.end()) {
		return false;
	}
	reading.script_path = path;
	reading.lines = site->lines;
	const auto scope = static_cast<std::size_t>(site - scopes.begin());
	reading.marks = read.marks_of_scope(scope);
	reading.unread = advisor::unread_text(read.unread_calls_of_scope(scope));
	reading.source_lines = advisor::source_lines(source, site->lines, MAX_SOURCE_LINES);
	reading.sources.push_back({ "A reading of {path}, lines {first} to {last}, and of the functions of that script "
								"that they call, less the cost scopes inside it.",
			{ { "path", path }, { "first", std::to_string(site->lines.first) },
					{ "last", std::to_string(site->lines.last) } } });
	return true;
}

} // namespace

godot::Ref<GubbinsAdvisor> GubbinsAdvisor::shared_;

void GubbinsAdvisor::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_static_method("GubbinsAdvisor", D_METHOD("get_shared"), &GubbinsAdvisor::get_shared);
	ClassDB::bind_method(D_METHOD("watch", "diagnosis"), &GubbinsAdvisor::watch);
	ClassDB::bind_method(D_METHOD("unwatch", "diagnosis"), &GubbinsAdvisor::unwatch);
	ClassDB::bind_method(D_METHOD("advise", "finding"), &GubbinsAdvisor::advise);
	ClassDB::bind_method(D_METHOD("get_state", "finding"), &GubbinsAdvisor::get_state);
	ClassDB::bind_method(D_METHOD("get_reason", "finding"), &GubbinsAdvisor::get_reason);
	ClassDB::bind_method(D_METHOD("gather_evidence", "finding"), &GubbinsAdvisor::gather_evidence);
	ClassDB::bind_method(D_METHOD("is_working"), &GubbinsAdvisor::is_working);
	ClassDB::bind_method(D_METHOD("advise_figures", "hot_path", "figures", "script"), &GubbinsAdvisor::advise_figures,
			DEFVAL(godot::Variant()));
	ClassDB::bind_method(D_METHOD("reload"), &GubbinsAdvisor::reload);
	ClassDB::bind_method(D_METHOD("get_rule_ids"), &GubbinsAdvisor::get_rule_ids);
	ClassDB::bind_method(D_METHOD("get_problems"), &GubbinsAdvisor::get_problems);
	ClassDB::bind_method(D_METHOD("set_rules", "rules"), &GubbinsAdvisor::set_rules);
	ClassDB::bind_method(D_METHOD("get_rules"), &GubbinsAdvisor::get_rules);
	ClassDB::bind_method(D_METHOD("set_calibration", "calibration"), &GubbinsAdvisor::set_calibration);
	ClassDB::bind_method(D_METHOD("get_calibration"), &GubbinsAdvisor::get_calibration);
	ClassDB::bind_method(D_METHOD("set_renderer", "renderer"), &GubbinsAdvisor::set_renderer);
	ClassDB::bind_method(D_METHOD("get_renderer"), &GubbinsAdvisor::get_renderer);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "rules", godot::PROPERTY_HINT_ARRAY_TYPE, "GubbinsRewriteRule"),
			"set_rules", "get_rules");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "calibration", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsCalibration",
						 godot::PROPERTY_USAGE_NONE),
			"set_calibration", "get_calibration");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "renderer"), "set_renderer", "get_renderer");

	BIND_ENUM_CONSTANT(STATE_NONE);
	BIND_ENUM_CONSTANT(STATE_GATHERING);
	BIND_ENUM_CONSTANT(STATE_READY);
	BIND_ENUM_CONSTANT(STATE_UNKNOWN);
	BIND_ENUM_CONSTANT(STATE_NOT_WORTH_IT);
}

GubbinsAdvisor::~GubbinsAdvisor() {
	stop_work();
	for (const Watch &watched : watches_) {
		listen(watched.diagnosis, false);
	}
}

void GubbinsAdvisor::start_shared() {
	shared_.instantiate();
	GubbinsRewriteSource::install(shared_);
}

void GubbinsAdvisor::free_shared() {
	GubbinsRewriteSource::install(godot::Ref<GubbinsRewriteSource>());
	shared_.unref();
}

bool GubbinsAdvisor::serves() const {
	return GubbinsModules::is_active(ADVISOR_MODULE);
}

// The watches and the cases.

void GubbinsAdvisor::listen(const godot::Ref<GubbinsDiagnosis> &diagnosis, bool on) {
	const godot::Callable raised = callable_mp(this, &GubbinsAdvisor::on_raised);
	const godot::Callable resolved = callable_mp(this, &GubbinsAdvisor::on_resolved);
	if (on) {
		diagnosis->connect(SIGNAL_RAISED, raised);
		diagnosis->connect(SIGNAL_RESOLVED, resolved);
	} else {
		diagnosis->disconnect(SIGNAL_RAISED, raised);
		diagnosis->disconnect(SIGNAL_RESOLVED, resolved);
	}
}

void GubbinsAdvisor::watch(const godot::Ref<GubbinsDiagnosis> &diagnosis) {
	if (diagnosis.is_null() || !serves()) {
		return;
	}
	for (Watch &watched : watches_) {
		if (watched.diagnosis == diagnosis) {
			++watched.holders;
			return;
		}
	}
	watches_.push_back(Watch{ diagnosis, 1 });
	listen(diagnosis, true);

	// A case kept from an earlier watch stands on while its finding does; what no longer stands anywhere goes.
	const godot::TypedArray<GubbinsFinding> standing = diagnosis->get_findings();
	const godot::ObjectID id(diagnosis->get_instance_id());
	std::erase_if(cases_, [&standing, &id](const Case &held) {
		return held.diagnosis == id ? !standing.has(held.finding) :
									  godot::ObjectDB::get_instance(held.diagnosis) == nullptr;
	});
	std::vector<godot::Ref<GubbinsFinding>> changed;
	for (Case &held : cases_) {
		if (held.diagnosis == id) {
			held.watched = true;
			changed.push_back(held.finding);
		}
	}
	for (int64_t index = 0; index < standing.size(); ++index) {
		const godot::Ref<GubbinsFinding> finding = standing[index];
		if (open_case(finding, **diagnosis)) {
			changed.push_back(finding);
		}
	}
	start_work();
	announce(changed);
}

void GubbinsAdvisor::unwatch(const godot::Ref<GubbinsDiagnosis> &diagnosis) {
	const auto found = std::find_if(watches_.begin(), watches_.end(),
			[&diagnosis](const Watch &watched) { return watched.diagnosis == diagnosis; });
	if (found == watches_.end()) {
		// Watched while the module is off, or never.
		return;
	}
	if (--found->holders > 0) {
		return;
	}
	watches_.erase(found);
	listen(diagnosis, false);
	const godot::ObjectID id(diagnosis->get_instance_id());
	std::erase_if(cases_, [&id](const Case &held) { return held.diagnosis == id && held.advice.is_null(); });
	for (Case &held : cases_) {
		held.watched = held.watched && held.diagnosis != id;
	}
	if (!is_gathering()) {
		stop_work();
	}
}

bool GubbinsAdvisor::open_case(const godot::Ref<GubbinsFinding> &finding, const GubbinsDiagnosis &diagnosis) {
	if (finding.is_null() || case_of(finding) != nullptr ||
			!advised_areas().has(string_of(area_of(**finding)))) {
		return false;
	}
	Case opened;
	opened.finding = finding;
	opened.diagnosis = godot::ObjectID(diagnosis.get_instance_id());
	cases_.push_back(std::move(opened));
	return true;
}

const GubbinsAdvisor::Case *GubbinsAdvisor::case_of(const godot::Ref<GubbinsFinding> &finding) const {
	for (const Case &held : cases_) {
		if (held.finding == finding) {
			return &held;
		}
	}
	return nullptr;
}

bool GubbinsAdvisor::is_gathering() const {
	return std::any_of(
			cases_.begin(), cases_.end(), [](const Case &held) { return held.state == AdviceState::GATHERING; });
}

void GubbinsAdvisor::on_raised(const godot::Ref<GubbinsFinding> &finding) {
	for (const Watch &watched : watches_) {
		if (watched.diagnosis->get_findings().has(finding)) {
			if (open_case(finding, **watched.diagnosis)) {
				start_work();
				announce({ finding });
			}
			return;
		}
	}
}

void GubbinsAdvisor::on_resolved(const godot::Ref<GubbinsFinding> &finding) {
	if (std::erase_if(cases_, [&finding](const Case &held) { return held.finding == finding; }) == 0) {
		return;
	}
	if (!is_gathering()) {
		stop_work();
	}
	announce({ finding });
}

void GubbinsAdvisor::announce(const std::vector<godot::Ref<GubbinsFinding>> &findings) {
	// A listener may let go of the last reference to this advisor as it is told.
	const godot::Ref<GubbinsAdvisor> kept(this);
	for (const godot::Ref<GubbinsFinding> &finding : findings) {
		announce_changed(finding);
	}
}

// The work: the scripts' scopes, their measurement, then the judgement.

void GubbinsAdvisor::start_work() {
	if (phase_ != Phase::IDLE || !is_gathering()) {
		return;
	}
	const std::string_view missing = figure_missing_module(ANY_SCOPE_FIGURE);
	if (!missing.empty()) {
		give_up({ CAPTURE_OFF, { { "module", std::string(missing) } } });
		return;
	}
	godot::SceneTree *tree = running_tree();
	if (tree == nullptr) {
		// Nothing runs that could be measured.
		give_up({ NOTHING_RAN, {} });
		return;
	}
	tree->connect(SIGNAL_PROCESS, callable_mp(this, &GubbinsAdvisor::on_frame));
	tree_id_ = godot::ObjectID(tree->get_instance_id());
	index_.refresh();
	phase_ = Phase::INDEXING;
}

void GubbinsAdvisor::stop_work() {
	if (phase_ == Phase::IDLE) {
		return;
	}
	phase_ = Phase::IDLE;
	if (godot::Object *tree = godot::ObjectDB::get_instance(tree_id_)) {
		tree->disconnect(SIGNAL_PROCESS, callable_mp(this, &GubbinsAdvisor::on_frame));
	}
	tree_id_ = godot::ObjectID();
	index_.cancel();
	gauge_.stop();
}

void GubbinsAdvisor::on_frame() {
	if (phase_ == Phase::INDEXING) {
		if (index_.collect()) {
			measure();
		}
	} else if (phase_ == Phase::MEASURING && gauge_.tick(now_usec())) {
		judge_paths();
	}
}

void GubbinsAdvisor::measure() {
	std::vector<HotPathCandidate> candidates;
	for (std::string &name : index_.names()) {
		// A script's scopes run in the step that its functions show; one no step of its script runs may run in either.
		HotPathCandidate candidate;
		candidate.in_process_step = false;
		candidate.in_physics_step = false;
		for (const ScopePlace &place : index_.places_of(name)) {
			const advisor::ScriptFunction &function = place.read->functions()[place.site().function];
			candidate.in_process_step =
					candidate.in_process_step || function.in_process_step || !function.per_frame;
			candidate.in_physics_step =
					candidate.in_physics_step || function.in_physics_step || !function.per_frame;
		}
		candidate.name = std::move(name);
		candidates.push_back(std::move(candidate));
	}
	if (candidates.empty()) {
		const bool no_source = index_.lacks_source();
		give_up({ no_source ? NO_SOURCE : NO_SCOPE, {} });
		return;
	}
	phase_ = Phase::MEASURING;
	gauge_.start(std::move(candidates), GubbinsHost::get_installed(), now_usec());
}

HotPathReading GubbinsAdvisor::reading_of(const MeasuredPath &path) const {
	HotPathReading reading;
	reading.name = path.candidate.name;
	for (std::size_t figure = 0; figure < advisor::HOT_FIGURE_COUNT; ++figure) {
		reading.figures.emplace_back(
				advisor::hot_figure_name(static_cast<advisor::HotFigure>(figure)), path.figures[figure]);
	}
	reading.sources.push_back({ "The cost scope {name}, measured in this run.", { { "name", reading.name } } });
	const std::vector<ScopePlace> places = index_.places_of(reading.name);
	read_source(reading, places);
	if (places.size() > 1) {
		reading.sources.push_back({ "The scripts begin a scope of this name at {count} places. The first is read.",
				{ { "count", std::to_string(places.size()) } } });
	}
	return reading;
}

void GubbinsAdvisor::read_source(HotPathReading &reading, const std::vector<ScopePlace> &places) const {
	for (const ScopePlace &place : places) {
		// The index read the file. What was measured is the script in use, whose text an edit of the file leaves
		// behind.
		const godot::Ref<godot::Script> script = load_if_exists<godot::Script>(string_of(place.script_path));
		if (script.is_null()) {
			continue;
		}
		const std::string source = utf8_of(script->get_source_code());
		const bool same = source_mark(source) == place.source;
		const std::shared_ptr<const advisor::StaticRead> read =
				same ? place.read : GubbinsStaticRead::read(script)->reading();
		if (read == nullptr || !read_path(reading, place.script_path, source, *read)) {
			continue;
		}
		if (!same) {
			reading.sources.push_back({ "The running script {path} differs from its file. The running one is read.",
					{ { "path", place.script_path } } });
		}
		return;
	}
	reading.sources.push_back({ "No running script shows where the scope {name} begins, so no source is read.",
			{ { "name", reading.name } } });
}

void GubbinsAdvisor::judge_paths() {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	const std::span<const MeasuredPath> paths = gauge_.measured();
	// Two findings behind the same path share its one judgement.
	std::map<std::size_t, godot::Ref<GubbinsAdvice>> judged;
	std::vector<godot::Ref<GubbinsFinding>> changed;
	for (Case &held : cases_) {
		if (held.state != AdviceState::GATHERING) {
			continue;
		}
		changed.push_back(held.finding);
		const std::string area = area_of(**held.finding);
		const auto hottest = std::find_if(paths.begin(), paths.end(),
				[&area](const MeasuredPath &path) { return can_be_behind(path.candidate, area); });
		if (hottest == paths.end()) {
			held.state = AdviceState::UNKNOWN;
			held.reason = { NOTHING_RAN, {} };
			continue;
		}
		godot::Ref<GubbinsAdvice> &advice = judged[static_cast<std::size_t>(hottest - paths.begin())];
		if (advice.is_null()) {
			advice = judge_.judge(reading_of(*hottest), **host);
		}
		held.advice = advice;
		if (advice->has_rewrite()) {
			held.state = AdviceState::READY;
		} else if (advice->content().strength == advisor::Strength::NOT_KNOWN) {
			held.state = AdviceState::UNKNOWN;
			held.reason = advice->content().why;
		} else {
			held.state = AdviceState::NOT_WORTH_IT;
		}
	}
	stop_work();
	announce(changed);
}

void GubbinsAdvisor::give_up(const advisor::Sentence &reason) {
	std::vector<godot::Ref<GubbinsFinding>> changed;
	for (Case &held : cases_) {
		if (held.state == AdviceState::GATHERING) {
			held.state = AdviceState::UNKNOWN;
			held.reason = reason;
			changed.push_back(held.finding);
		}
	}
	stop_work();
	announce(changed);
}

// What it answers.

GubbinsRewriteSource::Advice GubbinsAdvisor::advice_for(const godot::Ref<GubbinsFinding> &finding) const {
	Advice shown;
	const Case *held = case_of(finding);
	if (held == nullptr || !held->watched) {
		return shown;
	}
	shown.state = held->state;
	shown.reason = sentence_text(**GubbinsHost::get_installed(), held->reason);
	if (held->advice.is_valid()) {
		const GubbinsAdvice &advice = **held->advice;
		shown.hot_path = advice.get_place();
		shown.recommended = advice.get_recommended() + godot::String(". ") + advice.get_why();
		shown.strength = advice.get_strength_text();
		shown.gain = advice.get_gain();
		shown.steps = advice.get_steps();
		shown.why_not = advice.get_why_not();
		shown.sources = advice.get_sources();
	}
	return shown;
}

GubbinsRewriteSource::Prepared GubbinsAdvisor::prepare(const godot::Ref<GubbinsFinding> &finding) {
	Prepared prepared;
	prepared.evidence = gather_evidence(finding);
	if (prepared.evidence.is_valid()) {
		if (redactor_.is_null()) {
			redactor_ = GubbinsRedactor::for_this_game();
		}
		// One of its own for each prompt, since the view that asks gives it its guidebook.
		godot::Ref<GubbinsRewritePromptBuilder> builder;
		builder.instantiate();
		builder->set_redactor(redactor_);
		prepared.builder = builder;
	}
	return prepared;
}

godot::Ref<GubbinsEvidence> GubbinsAdvisor::gather_evidence(const godot::Ref<GubbinsFinding> &finding) {
	return get_state(finding) == STATE_READY ? GubbinsRewriteEvidence::gather_rewrite(finding, advise(finding)) :
											   godot::Ref<GubbinsRewriteEvidence>();
}

godot::Ref<GubbinsAdvice> GubbinsAdvisor::advise(const godot::Ref<GubbinsFinding> &finding) const {
	const Case *held = case_of(finding);
	return held != nullptr && held->watched ? held->advice : godot::Ref<GubbinsAdvice>();
}

GubbinsAdvisor::State GubbinsAdvisor::get_state(const godot::Ref<GubbinsFinding> &finding) const {
	const Case *held = case_of(finding);
	return held != nullptr && held->watched ? static_cast<State>(held->state) : STATE_NONE;
}

godot::String GubbinsAdvisor::get_reason(const godot::Ref<GubbinsFinding> &finding) const {
	return advice_for(finding).reason;
}

godot::Ref<GubbinsAdvice> GubbinsAdvisor::advise_figures(const godot::StringName &hot_path,
		const godot::Dictionary &figures, const godot::Ref<godot::Script> &script) {
	if (!serves()) {
		return godot::Ref<GubbinsAdvice>();
	}
	HotPathReading reading;
	reading.name = utf8_of(godot::String(hot_path));
	reading.sources.push_back({ "Figures given for {name}, not measured by the advisor.", { { "name", reading.name } } });
	const godot::Array ids = figures.keys();
	for (int64_t index = 0; index < ids.size(); ++index) {
		reading.figures.emplace_back(utf8_of(godot::String(ids[index])), number_or_nan(figures[ids[index]]));
	}
	if (script.is_valid()) {
		const godot::Ref<GubbinsStaticRead> source = GubbinsStaticRead::read(script);
		if (source->get_reason() == GubbinsStaticRead::REASON_SOURCE_UNAVAILABLE) {
			reading.sources.push_back({ NO_SOURCE, {} });
		} else if (source->reading() != nullptr) {
			read_path(reading, utf8_of(script->get_path()), utf8_of(script->get_source_code()), *source->reading());
		}
	}
	return judge_.judge(reading, **GubbinsHost::get_installed());
}

godot::PackedStringArray GubbinsAdvisor::get_rule_ids() {
	return serves() ? judge_.rule_ids() : godot::PackedStringArray();
}

godot::PackedStringArray GubbinsAdvisor::get_problems() {
	return serves() ? judge_.problems() : godot::PackedStringArray();
}

} // namespace gubbins
