#pragma once

#include <cstdint>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "modules/diagnose/gubbins_verify_source.h"
#include "modules/diagnose/logic/rule_engine.h"
#include "modules/guide/gubbins_guidance.h"

namespace gubbins {

/// The guidance a game has, by id: the shipped core pack (`addons/gubbins/guidance/core/`), then the packs of the
/// Project Setting `gubbins/guidance/packs`, in order, read as rule packs are (file-name order; a later guidance of an
/// id replaces an earlier one in its place; a missing folder or a file that is not a `GubbinsGuidance` reported). It
/// reads them at the first ask, never before, and again on `reload`.
///
/// The shared guidebook (`get_shared`) is every diagnosis's verify source while the guide module runs, so a resolved
/// finding is verified by its guidance's verify clause; a test makes its own with `guidance` of its own in place of the
/// packs. With the guide module off it reads nothing and knows no guidance, and `get_shared` is null.
class GubbinsGuidebook : public GubbinsVerifySource {
	GDCLASS(GubbinsGuidebook, GubbinsVerifySource)

protected:
	static void _bind_methods();

public:
	/// The game's guidebook, made at the first ask; null while the guide module is off.
	static godot::Ref<GubbinsGuidebook> get_shared();
	/// Lets the shared guidebook go; the library calls it as it unloads.
	static void free_shared();

	/// The guidance of `id`, or null for none.
	godot::Ref<GubbinsGuidance> get_guidance(const godot::StringName &id);
	/// The ids of every guidance, in the order loaded.
	godot::PackedStringArray get_ids();
	/// Each fault of the last load, one line each: the pack's folder or file, or the guidance's id, the field and the
	/// reason.
	godot::PackedStringArray get_problems();
	/// Reads the packs (or its own `guidance`) again now; every diagnosis that reads it compiles the verify clauses
	/// again.
	void reload();

	/// The guidance it holds in place of the packs (none: the packs).
	void set_guidance(const godot::TypedArray<GubbinsGuidance> &guidance);
	godot::TypedArray<GubbinsGuidance> get_guidance_list() const { return guidance_; }

	bool serves() const override;
	Clause verify_clause(const godot::StringName &guidance_id) override;
	int64_t get_revision() const override { return revision_; }

private:
	void ensure_loaded();
	const godot::Ref<GubbinsGuidance> *find(const godot::StringName &id) const;

	static godot::Ref<GubbinsGuidebook> shared_;

	godot::TypedArray<GubbinsGuidance> guidance_;
	std::vector<godot::Ref<GubbinsGuidance>> loaded_;
	std::vector<diagnose::LoadProblem> problems_;
	int64_t revision_ = 0;
	bool is_loaded_ = false;
};

} // namespace gubbins
