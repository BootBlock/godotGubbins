#include "modules/advisor/gubbins_advisor.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include <godot_cpp/classes/file_access.hpp>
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

/// Says in `reading` that `count` places begin its scope, so that none of them is read as the one measured.
void leave_unread(HotPathReading &reading, std::size_t count) {
	reading.sources.push_back({ "The scripts begin the scope {name} at {count} places, and its figures are of all of them. "
								"No source is read. Give each place a name of its own.",
			{ { "name", reading.name }, { "count", std::to_string(count) } } });
}

/// Reads the hot path that `reading` names from the script at `path`: its lines, its marks and what they call unread,
/// from `read`, and its text from `source`, which `read` is the reading of. The script must run a scope of that name at
/// one place: with none or more, nothing is read, and more are said.
void read_path(HotPathReading &reading, const std::string &path, const std::string &source,
		const advisor::StaticRead &read) {
	const std::size_t times = read.places_of(reading.name);
	if (times != 1) {
		if (times > 1) {
			leave_unread(reading, times);
		}
		return;
	}
	// The first of the ways to begin it holds the lines of the others.
	const std::span<const advisor::ScopeSite> scopes = read.scopes();
	const auto site = std::find_if(scopes.begin(), scopes.end(),
			[&reading](const advisor::ScopeSite &scope) { return scope.name == reading.name; });
	for (const advisor::ScopeSite &scope : scopes) {
		if (scope.name == reading.name) {
			reading.notes.subject = reading.notes.subject || !scope.subject.empty();
			reading.notes.elements = reading.notes.elements || scope.notes_elements;
			reading.notes.result = reading.notes.result || scope.notes_result;
		}
	}
	reading.script_path = path;
	reading.lines = site->lines;
	const auto scope = static_cast<std::size_t>(site - scopes.begin());
	reading.marks = read.marks_of_scope(scope);
	reading.unread = advisor::unread_text(read.unread_calls_of_scope(scope));
	reading.source_lines = advisor::source_lines(source, site->lines, MAX_SOURCE_LINES);
	reading.proof = std::make_shared<advisor::PathProof>(source, site->lines);
	reading.sources.push_back({ "A reading of {path}, lines {first} to {last}, and of the functions of that script "
								"that they call, less the cost scopes inside it.",
			{ { "path", path }, { "first", std::to_string(site->lines.first) },
					{ "last", std::to_string(site->lines.last) } } });
}

/// What the engine must be asked for the proof of `reading`; with no copy where the types could change nothing.
TypeReader::Question question_of(const HotPathReading &reading) {
	return { reading.script_path, reading.proof != nullptr ? reading.proof->copy() : std::string() };
}

/// A script's text and its reading, and whether they are the index's own of its file.
struct ScriptReading {
	std::string path;
	std::string source;
	std::shared_ptr<const advisor::StaticRead> read;
	bool as_indexed = true;
};

/// The reading of the text `source` of the script that `place` is in, the index's own where the text is the same.
ScriptReading reading_at(const ScopePlace &place, std::string source) {
	const bool same = source_mark(source) == place.source;
	std::shared_ptr<const advisor::StaticRead> read = same ?
			place.read :
			std::make_shared<const advisor::StaticRead>(advisor::StaticRead::of(source));
	return { place.script_path, std::move(source), std::move(read), same };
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

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "rules", godot::PROPERTY_HINT_ARRAY_TYPE, "GubbinsRewriteRule"),
			"set_rules", "get_rules");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "calibration", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsCalibration",
						 godot::PROPERTY_USAGE_NONE),
			"set_calibration", "get_calibration");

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
	types_.cancel();
	judge_.drop_ahead();
	readings_.clear();
	for (Case &held : cases_) {
		held.reading = NO_READING;
	}
}

void GubbinsAdvisor::on_frame() {
	if (phase_ == Phase::INDEXING) {
		if (index_.collect()) {
			measure();
		}
	} else if (phase_ == Phase::MEASURING) {
		if (gauge_.tick(now_usec())) {
			read_paths();
		}
	} else if (phase_ == Phase::READING_TYPES && types_.collect(now_usec())) {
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
	// The judgement follows the measuring, so the rules are needed then.
	judge_.load_ahead();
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
	read_source(reading, index_.places_of(reading.name));
	return reading;
}

void GubbinsAdvisor::read_source(HotPathReading &reading, const std::vector<ScopePlace> &places) const {
	// What was measured is a script in use, whose text an edit of its file leaves behind. One that the game never loaded
	// is not what ran, and to load it here would compile it.
	std::vector<ScriptReading> in_use;
	std::vector<const ScopePlace *> on_disk;
	std::size_t begun = 0;
	const std::string *last = nullptr;
	for (const ScopePlace &place : places) {
		// The places of one script follow each other.
		if (last != nullptr && *last == place.script_path) {
			continue;
		}
		last = &place.script_path;
		const godot::Ref<godot::Script> script = cached_or_null<godot::Script>(string_of(place.script_path));
		if (script.is_null()) {
			on_disk.push_back(&place);
			continue;
		}
		ScriptReading used = reading_at(place, utf8_of(script->get_source_code()));
		if (const std::size_t times = used.read->places_of(reading.name); times > 0) {
			begun += times;
			in_use.push_back(std::move(used));
		}
	}
	if (begun > 1) {
		leave_unread(reading, begun);
		return;
	}
	if (begun == 1) {
		const ScriptReading &used = in_use.front();
		read_path(reading, used.path, used.source, *used.read);
		if (!used.as_indexed) {
			reading.sources.push_back({ "The running script {path} differs from its file. The running one is read.",
					{ { "path", used.path } } });
		}
		return;
	}
	if (on_disk.size() > 1) {
		std::size_t on_files = 0;
		for (const ScopePlace *place : on_disk) {
			on_files += place->read->places_of(reading.name);
		}
		leave_unread(reading, on_files);
		return;
	}
	if (on_disk.size() == 1) {
		const ScopePlace &place = *on_disk.front();
		const ScriptReading file =
				reading_at(place, utf8_of(godot::FileAccess::get_file_as_string(string_of(place.script_path))));
		read_path(reading, file.path, file.source, *file.read);
		reading.sources.push_back({ "The script {path} is not in use now, so its file is read. What ran may differ.",
				{ { "path", file.path } } });
		return;
	}
	reading.sources.push_back({ "No running script shows where the scope {name} begins, so no source is read.",
			{ { "name", reading.name } } });
}

void GubbinsAdvisor::read_paths() {
	// A listener that is told of the advice may let go of the last reference to this advisor.
	const godot::Ref<GubbinsAdvisor> kept(this);
	const std::span<const MeasuredPath> paths = gauge_.measured();
	// Two findings behind the same path share its one reading.
	std::map<std::size_t, std::size_t> read;
	std::vector<TypeReader::Question> questions;
	std::vector<godot::Ref<GubbinsFinding>> unanswered;
	for (Case &held : cases_) {
		if (held.state != AdviceState::GATHERING) {
			continue;
		}
		const std::string area = area_of(**held.finding);
		const auto hottest = std::find_if(paths.begin(), paths.end(),
				[&area](const MeasuredPath &path) { return can_be_behind(path.candidate, area); });
		if (hottest == paths.end()) {
			held.state = AdviceState::UNKNOWN;
			held.reason = { NOTHING_RAN, {} };
			unanswered.push_back(held.finding);
			continue;
		}
		const auto [place, is_new] = read.emplace(static_cast<std::size_t>(hottest - paths.begin()), readings_.size());
		if (is_new) {
			readings_.push_back(reading_of(*hottest));
			questions.push_back(question_of(readings_.back()));
		}
		held.reading = place->second;
	}
	phase_ = Phase::READING_TYPES;
	types_.ask(questions, now_usec());
	if (types_.collect(now_usec())) {
		judge_paths();
	}
	announce(unanswered);
}

void GubbinsAdvisor::finish_proof(HotPathReading &reading) const {
	if (reading.proof == nullptr) {
		return;
	}
	advisor::PathProof &path = *reading.proof;
	if (path.proof().lacks_types) {
		const TypeReader::Answer *answer = types_.answer_to(question_of(reading));
		if (answer != nullptr) {
			path.hear(*answer);
		}
		if (path.proof().lacks_types) {
			reading.types = path.knows_types() ? advisor::TypeGap::NOT_TYPED :
					TypeReader::is_allowed()   ? advisor::TypeGap::NOT_ANSWERED :
												 advisor::TypeGap::NOT_ASKED;
		}
	}
	const advisor::KernelProof &proof = path.proof();
	if (proof.lacks_types) {
		reading.sources.push_back({ std::string(advisor::type_gap_text(reading.types)), {} });
	} else if (std::find(proof.holds.begin(), proof.holds.end(), true) == proof.holds.end()) {
		if (proof.line > 0) {
			reading.sources.push_back({ "Nothing proves that the work can leave the main thread. The proof stops at line {line}.",
					{ { "line", std::to_string(proof.line) } } });
		} else {
			reading.sources.push_back({ "Nothing proves that the work can leave the main thread.", {} });
		}
	} else {
		if (proof.uses_members) {
			reading.sources.push_back({ "The proof holds only while no other code uses the script's variables that the hot path "
										"reads or writes.",
					{} });
		}
		if (proof.calls_replaceable) {
			reading.sources.push_back({ "The proof is of this script. A script that extends it can replace a function that "
										"the hot path calls.",
					{} });
		}
		if (proof[advisor::Kernel::COMPUTE] || proof[advisor::Kernel::VERTEX]) {
			reading.sources.push_back({ "The proof does not check that the loop writes every element of the buffer.", {} });
		}
	}
}

void GubbinsAdvisor::judge_paths() {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	std::vector<godot::Ref<GubbinsAdvice>> judged;
	judged.reserve(readings_.size());
	for (HotPathReading &reading : readings_) {
		finish_proof(reading);
		judged.push_back(judge_.judge(reading, **host));
	}
	std::vector<godot::Ref<GubbinsFinding>> changed;
	for (Case &held : cases_) {
		if (held.state != AdviceState::GATHERING || held.reading == NO_READING) {
			continue;
		}
		changed.push_back(held.finding);
		held.advice = judged[held.reading];
		if (held.advice->has_rewrite()) {
			held.state = AdviceState::READY;
		} else if (held.advice->content().strength == advisor::Strength::NOT_KNOWN) {
			held.state = AdviceState::UNKNOWN;
			held.reason = held.advice->content().why;
		} else {
			held.state = AdviceState::NOT_WORTH_IT;
		}
	}
	stop_work();
	// Those that opened while the types were read have no measurement yet.
	start_work();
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
	bool proof_given = false;
	for (int64_t index = 0; index < ids.size(); ++index) {
		reading.figures.emplace_back(utf8_of(godot::String(ids[index])), number_or_nan(figures[ids[index]]));
		proof_given = proof_given || reading.figures.back().first.starts_with(advisor::PROOF_PREFIX);
	}
	if (script.is_valid()) {
		const godot::Ref<GubbinsStaticRead> source = GubbinsStaticRead::read(script);
		if (source->get_reason() == GubbinsStaticRead::REASON_SOURCE_UNAVAILABLE) {
			reading.sources.push_back({ NO_SOURCE, {} });
		} else if (source->reading() != nullptr) {
			read_path(reading, utf8_of(script->get_path()), utf8_of(script->get_source_code()), *source->reading());
		}
	}
	if (proof_given) {
		reading.proof.reset();
	}
	finish_proof(reading);
	return judge_.judge(reading, **GubbinsHost::get_installed());
}

godot::PackedStringArray GubbinsAdvisor::get_rule_ids() {
	return serves() ? judge_.rule_ids() : godot::PackedStringArray();
}

godot::PackedStringArray GubbinsAdvisor::get_problems() {
	return serves() ? judge_.problems() : godot::PackedStringArray();
}

} // namespace gubbins
