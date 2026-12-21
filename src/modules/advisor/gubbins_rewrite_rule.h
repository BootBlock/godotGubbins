#pragma once

#include <cstdint>

#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/core/binder_common.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "modules/advisor/logic/rewrite_target.h"
#include "modules/advisor/logic/verdict.h"

namespace gubbins {

/// What rules a rewrite out though its signals hold: a snapshot over the hot path's metrics (`when`) and the reason
/// shown for it (`reason`, an English source string that may name metrics as `{hot.unseen}`). `engine_bound` says that
/// the path's time is the engine's own, so no language takes it away.
class GubbinsRewriteBlocker : public godot::Resource {
	GDCLASS(GubbinsRewriteBlocker, godot::Resource)

protected:
	static void _bind_methods();

public:
	void set_when(const godot::String &when) { when_ = when; }
	godot::String get_when() const { return when_; }
	void set_reason(const godot::String &reason) { reason_ = reason; }
	godot::String get_reason() const { return reason_; }
	void set_engine_bound(bool engine_bound) { engine_bound_ = engine_bound; }
	bool is_engine_bound() const { return engine_bound_; }

private:
	godot::String when_;
	godot::String reason_;
	bool engine_bound_ = false;
};

/// One rule of the rewrite advisor, a text resource: a change it can advise for a hot path (`target`, and for one that
/// is not a port, which `step`), when it fits (`when`), how sure that is (`confidence`, from 0 to 1), what rules it out
/// all the same (`blockers`, the first that holds giving the reason), why it is not advised where `when` does not hold
/// (`not_held_reason`), and why it is (`why`). `renderers` lists the renderers its change can run with, as a
/// `GubbinsRule`'s does (none: all), and `renderer_reason` says why it is not advised with another. The gain of a port
/// is the calibration's for its `gain_shape`, and what the change costs is its guidance's (`guidance_id`): the fixes
/// with their trade-offs.
///
/// Unlike a `GubbinsRule`, it judges one reading of one hot path, once. Its expressions are those of the trigger
/// language with no `for` and no `slope`, over the metrics `hot.*` (the path's cost scope), `static.*` (the reading of
/// its source), `calibration.ratio` and `budget.*`. A figure that is not measured never makes one hold, and a rule
/// whose `why` names one is not judged. A pack is a
/// folder of these; a fault leaves its rule out, reported with the id, the field and the column.
class GubbinsRewriteRule : public godot::Resource {
	GDCLASS(GubbinsRewriteRule, godot::Resource)

protected:
	static void _bind_methods();

public:
	/// What it advises, in the order the advisor weighs them. The same order as `advisor::Target`.
	enum Target {
		TARGET_DO_LESS_WORK = static_cast<int>(advisor::Target::DO_LESS_WORK),
		TARGET_SCRIPT_FIX = static_cast<int>(advisor::Target::SCRIPT_FIX),
		TARGET_GPU_COMPUTE = static_cast<int>(advisor::Target::GPU_COMPUTE),
		TARGET_GPU_VERTEX = static_cast<int>(advisor::Target::GPU_VERTEX),
		TARGET_GPU_FRAGMENT = static_cast<int>(advisor::Target::GPU_FRAGMENT),
		TARGET_NATIVE_CPP = static_cast<int>(advisor::Target::NATIVE_CPP),
	};

	/// Which step of doing less work, or of a cheaper script; `STEP_NONE` for a port. The same order as
	/// `advisor::Step`.
	enum Step {
		STEP_NONE = static_cast<int>(advisor::Step::NONE),
		STEP_CADENCE = static_cast<int>(advisor::Step::CADENCE),
		STEP_VISIBILITY = static_cast<int>(advisor::Step::VISIBILITY),
		STEP_EVALUATE_WHEN_DRAWN = static_cast<int>(advisor::Step::EVALUATE_WHEN_DRAWN),
		STEP_CACHE = static_cast<int>(advisor::Step::CACHE),
		STEP_TYPING = static_cast<int>(advisor::Step::TYPING),
		STEP_CACHING = static_cast<int>(advisor::Step::CACHING),
		STEP_FEWER_ENGINE_CALLS = static_cast<int>(advisor::Step::FEWER_ENGINE_CALLS),
		STEP_SERVER_API = static_cast<int>(advisor::Step::SERVER_API),
		STEP_WORKER_THREAD = static_cast<int>(advisor::Step::WORKER_THREAD),
		STEP_ALGORITHM = static_cast<int>(advisor::Step::ALGORITHM),
	};

	void set_id(const godot::String &id) { id_ = id; }
	godot::String get_id() const { return id_; }
	void set_version(int32_t version) { version_ = version; }
	int32_t get_version() const { return version_; }
	void set_title(const godot::StringName &key) { title_ = key; }
	godot::StringName get_title() const { return title_; }
	void set_target(Target target);
	Target get_target() const { return target_; }
	void set_step(Step step);
	Step get_step() const { return step_; }
	void set_renderers(const godot::PackedStringArray &renderers) { renderers_ = renderers; }
	godot::PackedStringArray get_renderers() const { return renderers_; }
	void set_renderer_reason(const godot::String &reason) { renderer_reason_ = reason; }
	godot::String get_renderer_reason() const { return renderer_reason_; }
	void set_when(const godot::String &when) { when_ = when; }
	godot::String get_when() const { return when_; }
	void set_confidence(const godot::String &confidence) { confidence_ = confidence; }
	godot::String get_confidence() const { return confidence_; }
	void set_blockers(const godot::TypedArray<GubbinsRewriteBlocker> &blockers) { blockers_ = blockers; }
	godot::TypedArray<GubbinsRewriteBlocker> get_blockers() const { return blockers_; }
	void set_not_held_reason(const godot::String &reason) { not_held_reason_ = reason; }
	godot::String get_not_held_reason() const { return not_held_reason_; }
	void set_why(const godot::String &why) { why_ = why; }
	godot::String get_why() const { return why_; }
	void set_gain_shape(const godot::String &shape) { gain_shape_ = shape; }
	godot::String get_gain_shape() const { return gain_shape_; }
	void set_guidance_id(const godot::StringName &id) { guidance_id_ = id; }
	godot::StringName get_guidance_id() const { return guidance_id_; }
	void set_enabled(bool enabled) { enabled_ = enabled; }
	bool get_enabled() const { return enabled_; }

	/// The rule as the verdict takes it.
	advisor::RewriteRuleSpec to_spec() const;

private:
	godot::String id_;
	int32_t version_ = 1;
	godot::StringName title_;
	Target target_ = TARGET_DO_LESS_WORK;
	Step step_ = STEP_NONE;
	godot::PackedStringArray renderers_;
	godot::String renderer_reason_;
	godot::String when_;
	godot::String confidence_;
	godot::TypedArray<GubbinsRewriteBlocker> blockers_;
	godot::String not_held_reason_;
	godot::String why_;
	godot::String gain_shape_;
	godot::StringName guidance_id_;
	bool enabled_ = true;
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsRewriteRule::Target);
VARIANT_ENUM_CAST(gubbins::GubbinsRewriteRule::Step);
