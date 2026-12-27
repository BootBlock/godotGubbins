#pragma once

#include <cstdint>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/core/binder_common.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include "modules/diagnose/gubbins_diagnosis.h"
#include "modules/diagnose/gubbins_finding.h"
#include "modules/guide/gubbins_evidence.h"
#include "modules/guide/gubbins_prompt_builder.h"
#include "modules/guide/gubbins_rewrite_source.h"

namespace gubbins {

/// A rewrite source a script sets, for a view to ask in place of the one a module installs, as `GubbinsScriptedMetrics`
/// stands in for the live metrics: a check or a tool gives each finding its advice and what its prompt is built from,
/// with no hot path measured and no script read. It answers only what it was given, and counts what it is asked.
class GubbinsScriptedRewriteSource : public GubbinsRewriteSource {
	GDCLASS(GubbinsScriptedRewriteSource, GubbinsRewriteSource)

protected:
	static void _bind_methods();

public:
	/// How far the advice on a finding is, as a script names it.
	enum State {
		STATE_NONE = static_cast<int>(AdviceState::NONE), ///< There is no advice on the finding.
		STATE_GATHERING = static_cast<int>(AdviceState::GATHERING), ///< The hot paths are being measured.
		STATE_READY = static_cast<int>(AdviceState::READY), ///< The advice stands.
		STATE_UNKNOWN = static_cast<int>(AdviceState::UNKNOWN), ///< There can be none: the text `reason` says why.
		/// The advice stands, and is that no change is worth making: there is no prompt.
		STATE_NOT_WORTH_IT = static_cast<int>(AdviceState::NOT_WORTH_IT),
	};

	/// Gives `finding` the advice `state` with its `texts`, and emits `advice_changed`. The texts are the fields of
	/// `GubbinsRewriteSource::Advice` by name: `reason`, `hot_path`, `recommended`, `strength` and `gain`, each a
	/// `String`, and `steps`, `why_not` and `sources`, each a `PackedStringArray`; one left out is empty.
	void set_advice(const godot::Ref<GubbinsFinding> &finding, State state, const godot::Dictionary &texts);
	/// Gives `finding` what its rewrite prompt is built from (null: nothing).
	void set_prepared(const godot::Ref<GubbinsFinding> &finding, const godot::Ref<GubbinsEvidence> &evidence,
			const godot::Ref<GubbinsPromptBuilder> &builder);

	/// Whether it advises (true until set).
	void set_serving(bool serving) { serving_ = serving; }
	bool is_serving() const { return serving_; }

	/// How many watches `diagnosis` has now, and how many times the advice on a finding was asked for.
	int64_t get_watch_count(const godot::Ref<GubbinsDiagnosis> &diagnosis) const;
	int64_t get_ask_count() const { return asks_; }

	/// Makes it the source every view asks when it is next shown, in place of the one installed; `uninstall` puts that
	/// one back.
	void install_scripted();
	void uninstall_scripted();

	bool serves() const override { return serving_; }
	void watch(const godot::Ref<GubbinsDiagnosis> &diagnosis) override;
	void unwatch(const godot::Ref<GubbinsDiagnosis> &diagnosis) override;
	Advice advice_for(const godot::Ref<GubbinsFinding> &finding) const override;
	Prepared prepare(const godot::Ref<GubbinsFinding> &finding) override;

private:
	/// What it was given for one finding.
	struct Entry {
		godot::Ref<GubbinsFinding> finding;
		Advice advice;
		Prepared prepared;
	};

	/// The entry of `finding`, made empty where there is none.
	Entry &entry_of(const godot::Ref<GubbinsFinding> &finding);

	std::vector<Entry> entries_;
	/// Each watch, a diagnosis watched twice in it twice.
	std::vector<godot::Ref<GubbinsDiagnosis>> watched_;
	/// The source it took the place of.
	godot::Ref<GubbinsRewriteSource> replaced_;
	/// Counted where the views only read.
	mutable int64_t asks_ = 0;
	bool serving_ = true;
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsScriptedRewriteSource::State);
