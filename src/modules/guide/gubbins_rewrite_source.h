#pragma once

#include <cstdint>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "modules/diagnose/gubbins_diagnosis.h"
#include "modules/diagnose/gubbins_finding.h"
#include "modules/guide/gubbins_evidence.h"
#include "modules/guide/gubbins_prompt_builder.h"

namespace gubbins {

/// Where the guide module finds the advice to rewrite a finding's hot path, and what a "Copy rewrite prompt" is built
/// from. A module that advises installs one while it runs; with none installed there is no advice, and the findings
/// view shows none. Guide names no such module itself, so it is built and runs without one.
///
/// A view watches its diagnosis (`watch`) while it shows its findings, so a source works only for findings someone
/// looks at. `advice_changed(finding)` is emitted on the main thread when `advice_for(finding)` answers differently.
class GubbinsRewriteSource : public godot::RefCounted {
	GDCLASS(GubbinsRewriteSource, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// How far the advice on a finding is.
	enum class AdviceState : std::uint8_t {
		NONE, ///< The finding is not one it advises on, or is not watched.
		GATHERING, ///< It is measuring the hot paths.
		READY, ///< The advice stands: `prepare` answers.
		UNKNOWN, ///< It cannot advise: `Advice::reason` says why.
		/// The advice stands, and is that no change is worth making: its texts are there to show, but there is nothing
		/// to write a prompt for, so `prepare` answers nothing.
		NOT_WORTH_IT,
	};

	/// The advice on one finding as a view shows it, every text in the host's language.
	struct Advice {
		AdviceState state = AdviceState::NONE;
		/// Why there is no advice, where `state` is `UNKNOWN`.
		godot::String reason;
		/// The hot path it is about: its scope's name, and where it is in the source.
		godot::String hot_path;
		/// What it recommends, how strongly, and what it gains.
		godot::String recommended;
		godot::String strength;
		godot::String gain;
		/// What to do before it, in order.
		godot::PackedStringArray steps;
		/// Why each other rewrite was not chosen.
		godot::PackedStringArray why_not;
		/// What it rests on.
		godot::PackedStringArray sources;
	};

	/// What a rewrite prompt is built from: the evidence (a bundle writes it as it writes any), and the builder that
	/// builds the prompt and, once a bundle is written, builds it again. A view with a guidebook of its own gives it to
	/// the builder, so no two views share one. Both null for a finding with no advice ready.
	struct Prepared {
		godot::Ref<GubbinsEvidence> evidence;
		godot::Ref<GubbinsPromptBuilder> builder;
	};

	/// Whether it advises now (false while its module is off): a view asks nothing of one that does not.
	virtual bool serves() const { return false; }
	/// Starts and stops advising on the standing findings of `diagnosis`; each watch is matched by one unwatch.
	virtual void watch(const godot::Ref<GubbinsDiagnosis> & /*diagnosis*/) {}
	virtual void unwatch(const godot::Ref<GubbinsDiagnosis> & /*diagnosis*/) {}
	/// The advice on `finding` now.
	virtual Advice advice_for(const godot::Ref<GubbinsFinding> & /*finding*/) const { return Advice{}; }
	/// What the rewrite prompt of `finding` is built from.
	virtual Prepared prepare(const godot::Ref<GubbinsFinding> & /*finding*/) { return Prepared{}; }

	/// Makes `source` the one every view asks (null for none); a module that advises installs its own as it starts.
	static void install(const godot::Ref<GubbinsRewriteSource> &source);
	/// The one installed while it advises, or null.
	static godot::Ref<GubbinsRewriteSource> get_serving() {
		return installed_.is_valid() && installed_->serves() ? installed_ : godot::Ref<GubbinsRewriteSource>();
	}
	/// The one installed, or null.
	static godot::Ref<GubbinsRewriteSource> get_installed() { return installed_; }

protected:
	/// Emits `advice_changed(finding)`; on the main thread.
	void announce_changed(const godot::Ref<GubbinsFinding> &finding);

private:
	static godot::Ref<GubbinsRewriteSource> installed_;
};

} // namespace gubbins
