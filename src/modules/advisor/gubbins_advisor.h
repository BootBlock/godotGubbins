#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/core/binder_common.hpp>
#include <godot_cpp/core/object_id.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/gubbins_redactor.h"
#include "modules/advisor/gubbins_advice.h"
#include "modules/advisor/gubbins_calibration.h"
#include "modules/advisor/gubbins_rewrite_rule.h"
#include "modules/advisor/hot_path_gauge.h"
#include "modules/advisor/logic/sentence.h"
#include "modules/advisor/rewrite_judge.h"
#include "modules/advisor/scope_site_index.h"
#include "modules/advisor/type_reader.h"
#include "modules/guide/gubbins_rewrite_source.h"

namespace gubbins {

/// Advises which change a finding's hot path needs: do less work, a cheaper script, or C++ in a GDExtension.
/// It is the rewrite source a findings view asks while the advisor module runs, and works only for a diagnosis that is
/// watched (`watch`, `unwatch`): for each standing finding of an area in `gubbins/advisor/areas` it finds the project's
/// cost scopes in its scripts (on a worker thread), measures them for one window, and judges the costliest by the
/// rewrite rules. Then it lets everything go, so with no such finding it does nothing at all: no frame signal, no
/// figure held, no file read.
///
/// The hot path of a finding is the costliest cost scope that the finding's step of the frame can run, by its own time
/// on the main thread, less that of the scopes nested in it: a scope that only `_physics_process` runs is never behind
/// a `cpu` finding, nor one that it never runs behind a `physics` one. A scope is found by a name that its script
/// writes as a literal or a constant.
///
/// `advise_figures` judges figures a caller gives, with nothing measured: for a check or a tool.
class GubbinsAdvisor : public GubbinsRewriteSource {
	GDCLASS(GubbinsAdvisor, GubbinsRewriteSource)

protected:
	static void _bind_methods();

public:
	/// How far the advice on a finding is, as a script names it. The values are `GubbinsRewriteSource::AdviceState`'s.
	enum State {
		STATE_NONE = static_cast<int>(AdviceState::NONE), ///< It does not advise on the finding, or it is not watched.
		STATE_GATHERING = static_cast<int>(AdviceState::GATHERING), ///< It is measuring the hot paths.
		STATE_READY = static_cast<int>(AdviceState::READY), ///< The advice stands, with a prompt to build.
		STATE_UNKNOWN = static_cast<int>(AdviceState::UNKNOWN), ///< It cannot advise: `get_reason` says why.
		STATE_NOT_WORTH_IT = static_cast<int>(AdviceState::NOT_WORTH_IT), ///< The advice is that no change is worth it.
	};

	~GubbinsAdvisor() override;

	/// The advisor every view asks while the module runs, or null.
	static godot::Ref<GubbinsAdvisor> get_shared() { return shared_; }
	/// Makes the shared advisor and installs it as the rewrite source; the module calls it as it starts.
	static void start_shared();
	/// Takes the installed source away, then lets the shared advisor go; the module calls it as the library unloads.
	static void free_shared();

	bool serves() const override;
	void watch(const godot::Ref<GubbinsDiagnosis> &diagnosis) override;
	void unwatch(const godot::Ref<GubbinsDiagnosis> &diagnosis) override;
	Advice advice_for(const godot::Ref<GubbinsFinding> &finding) const override;
	Prepared prepare(const godot::Ref<GubbinsFinding> &finding) override;

	/// The advice on `finding`, or null while there is none.
	godot::Ref<GubbinsAdvice> advise(const godot::Ref<GubbinsFinding> &finding) const;
	State get_state(const godot::Ref<GubbinsFinding> &finding) const;
	/// Why there is no advice on `finding`, where its state is `STATE_UNKNOWN`.
	godot::String get_reason(const godot::Ref<GubbinsFinding> &finding) const;
	/// What the rewrite prompt of `finding` is built from (`GubbinsRewritePromptBuilder`), or null with nothing to
	/// write.
	godot::Ref<GubbinsEvidence> gather_evidence(const godot::Ref<GubbinsFinding> &finding);
	/// Whether it is reading scripts or measuring now.
	bool is_working() const { return phase_ != Phase::IDLE; }

	/// The advice on the hot path of the cost scope `hot_path`, by `figures` alone (a metric id to a number: `hot.ms`,
	/// `static.nested_same`, `budget.process_ms`), measuring nothing. With `script`, the marks of its source around that
	/// scope stand for each `static.*` figure not given, and what is proven of it stands where no `proof.*` is given. Null while the module is off.
	godot::Ref<GubbinsAdvice> advise_figures(const godot::StringName &hot_path, const godot::Dictionary &figures,
			const godot::Ref<godot::Script> &script);

	/// Reads the packs, the overrides and the calibration again at the next advice.
	void reload() { judge_.reload(); }
	/// The ids of the rules loaded, and each fault of the load, one line each. Either loads them first.
	godot::PackedStringArray get_rule_ids();
	godot::PackedStringArray get_problems();
	/// The rules it judges by in place of the packs (none: the packs).
	void set_rules(const godot::TypedArray<GubbinsRewriteRule> &rules) { judge_.set_rules(rules); }
	godot::TypedArray<GubbinsRewriteRule> get_rules() const { return judge_.rules(); }
	/// The calibration it reads in place of the shipped one (null: the shipped one).
	void set_calibration(const godot::Ref<GubbinsCalibration> &calibration) { judge_.set_calibration(calibration); }
	godot::Ref<GubbinsCalibration> get_calibration() const { return judge_.calibration(); }

private:
	enum class Phase : std::uint8_t {
		IDLE,
		INDEXING, ///< The scripts are being read, on a worker.
		MEASURING,
		READING_TYPES, ///< The engine is asked for types, in a process of its own.
	};

	/// A diagnosis watched, and by how many.
	struct Watch {
		godot::Ref<GubbinsDiagnosis> diagnosis;
		std::uint32_t holders = 0;
	};

	/// The advice on one finding, kept while the finding stands, so a view hidden and shown again measures nothing
	/// twice.
	struct Case {
		godot::Ref<GubbinsFinding> finding;
		godot::ObjectID diagnosis;
		/// Whether its diagnosis is watched now.
		bool watched = true;
		AdviceState state = AdviceState::GATHERING;
		advisor::Sentence reason;
		godot::Ref<GubbinsAdvice> advice;
		/// The place of its hot path in `readings_`, or `NO_READING`.
		std::size_t reading = NO_READING;
	};
	/// The reading of a case that opened after the hot paths were measured, and of one with no hot path.
	static constexpr std::size_t NO_READING = static_cast<std::size_t>(-1);

	const Case *case_of(const godot::Ref<GubbinsFinding> &finding) const;
	/// Opens a case for `finding` of `diagnosis` where its area is one it advises on and it has none; answers whether.
	bool open_case(const godot::Ref<GubbinsFinding> &finding, const GubbinsDiagnosis &diagnosis);
	bool is_gathering() const;
	void on_raised(const godot::Ref<GubbinsFinding> &finding);
	void on_resolved(const godot::Ref<GubbinsFinding> &finding);
	void listen(const godot::Ref<GubbinsDiagnosis> &diagnosis, bool on);

	/// Starts working for the cases that gather, unless it is at it already.
	void start_work();
	/// Stops working and lets go of everything it held for it.
	void stop_work();
	void on_frame();
	/// Starts measuring the scopes the index found, or answers why it cannot.
	void measure();
	/// Reads the hot path of every case that gathers, and asks for the types that its proof lacks. A case that no measured
	/// path fits is answered at once.
	void read_paths();
	/// Judges what was read for every case that it was read for.
	void judge_paths();
	/// Gives `reading`'s proof the types that the engine told, and says in `reading` what is proven or what is missing.
	void finish_proof(HotPathReading &reading) const;
	/// Answers every case that gathers with `reason`: there can be no advice.
	void give_up(const advisor::Sentence &reason);
	/// Tells whoever watches that the advice on each of `findings` changed; the state is whole before the first is
	/// told.
	void announce(const std::vector<godot::Ref<GubbinsFinding>> &findings);
	/// What is known of one measured path, for the judge.
	HotPathReading reading_of(const MeasuredPath &path) const;
	/// Reads where the path begins into `reading`: from the one script in use whose source begins a scope of its name,
	/// or, with none in use, from the one file of `places` as text. With more than one, nothing says which was measured,
	/// and none is read. No script is loaded for it.
	void read_source(HotPathReading &reading, const std::vector<ScopePlace> &places) const;

	static godot::Ref<GubbinsAdvisor> shared_;

	std::vector<Watch> watches_;
	std::vector<Case> cases_;
	RewriteJudge judge_;
	ScopeSiteIndex index_;
	HotPathGauge gauge_;
	TypeReader types_;
	/// Each hot path that is to be judged, once.
	std::vector<HotPathReading> readings_;
	/// What each prompt's builder redacts with, made at the first and kept.
	godot::Ref<GubbinsRedactor> redactor_;
	Phase phase_ = Phase::IDLE;
	godot::ObjectID tree_id_;
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsAdvisor::State);
