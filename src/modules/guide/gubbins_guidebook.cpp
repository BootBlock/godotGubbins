#include "modules/guide/gubbins_guidebook.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>

#include "core/gubbins_modules.h"
#include "core/resource_packs.h"
#include "core/text.h"
#include "modules/guide/guide_settings.h"

namespace gubbins {

godot::Ref<GubbinsGuidebook> GubbinsGuidebook::shared_;

void GubbinsGuidebook::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_static_method("GubbinsGuidebook", D_METHOD("get_shared"), &GubbinsGuidebook::get_shared);
	ClassDB::bind_method(D_METHOD("get_guidance", "id"), &GubbinsGuidebook::get_guidance);
	ClassDB::bind_method(D_METHOD("get_ids"), &GubbinsGuidebook::get_ids);
	ClassDB::bind_method(D_METHOD("get_problems"), &GubbinsGuidebook::get_problems);
	ClassDB::bind_method(D_METHOD("reload"), &GubbinsGuidebook::reload);
	ClassDB::bind_method(D_METHOD("set_guidance", "guidance"), &GubbinsGuidebook::set_guidance);
	ClassDB::bind_method(D_METHOD("get_guidance_list"), &GubbinsGuidebook::get_guidance_list);
	ClassDB::bind_method(D_METHOD("get_revision"), &GubbinsGuidebook::get_revision);
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "guidance", godot::PROPERTY_HINT_ARRAY_TYPE, "GubbinsGuidance"),
			"set_guidance", "get_guidance_list");
}

godot::Ref<GubbinsGuidebook> GubbinsGuidebook::get_shared() {
	if (!GubbinsModules::is_active(GUIDE_MODULE)) {
		return godot::Ref<GubbinsGuidebook>();
	}
	if (shared_.is_null()) {
		shared_.instantiate();
	}
	return shared_;
}

void GubbinsGuidebook::free_shared() {
	shared_.unref();
}

bool GubbinsGuidebook::serves() const {
	return GubbinsModules::is_active(GUIDE_MODULE);
}

void GubbinsGuidebook::set_guidance(const godot::TypedArray<GubbinsGuidance> &guidance) {
	guidance_ = guidance;
	is_loaded_ = false;
	++revision_;
}

void GubbinsGuidebook::reload() {
	is_loaded_ = false;
	++revision_;
	ensure_loaded();
}

void GubbinsGuidebook::ensure_loaded() {
	if (is_loaded_ || !serves()) {
		return;
	}
	is_loaded_ = true;
	loaded_.clear();
	problems_.clear();
	std::vector<godot::Ref<GubbinsGuidance>> collected;
	if (guidance_.is_empty()) {
		const PackContents contents = collect_pack(configured_packs(CORE_GUIDANCE_PACK, GUIDANCE_PACKS_SETTING),
				CORE_GUIDANCE_PACK, GubbinsGuidance::get_class_static());
		for (const godot::Ref<godot::Resource> &resource : contents.resources) {
			collected.emplace_back(resource);
		}
		for (const PackProblem &problem : contents.problems) {
			problems_.push_back(diagnose::LoadProblem{ utf8_of(problem.path), "pack", 0, problem.reason });
		}
	} else {
		for (int64_t index = 0; index < guidance_.size(); ++index) {
			const godot::Ref<GubbinsGuidance> guidance = guidance_[index];
			if (guidance.is_valid()) {
				collected.push_back(guidance);
			}
		}
	}
	// A later guidance of an id replaces the earlier in its place, as a later rule does.
	for (const godot::Ref<GubbinsGuidance> &guidance : collected) {
		if (guidance->get_id().is_empty()) {
			problems_.push_back(diagnose::LoadProblem{ "(a guidance with no id)", "id", 0, "a guidance needs an id" });
			continue;
		}
		bool replaced = false;
		for (godot::Ref<GubbinsGuidance> &known : loaded_) {
			if (known->get_id() == guidance->get_id()) {
				known = guidance;
				replaced = true;
			}
		}
		if (!replaced) {
			loaded_.push_back(guidance);
		}
	}
	for (const diagnose::LoadProblem &problem : problems_) {
		ERR_PRINT("godotGubbins: a guidance did not load: " + string_of(problem.message()));
	}
}

const godot::Ref<GubbinsGuidance> *GubbinsGuidebook::find(const godot::StringName &id) const {
	for (const godot::Ref<GubbinsGuidance> &guidance : loaded_) {
		if (guidance->get_id() == id) {
			return &guidance;
		}
	}
	return nullptr;
}

godot::Ref<GubbinsGuidance> GubbinsGuidebook::get_guidance(const godot::StringName &id) {
	ensure_loaded();
	const godot::Ref<GubbinsGuidance> *found = find(id);
	return found != nullptr ? *found : godot::Ref<GubbinsGuidance>();
}

godot::PackedStringArray GubbinsGuidebook::get_ids() {
	ensure_loaded();
	godot::PackedStringArray ids;
	for (const godot::Ref<GubbinsGuidance> &guidance : loaded_) {
		ids.push_back(guidance->get_id());
	}
	return ids;
}

godot::PackedStringArray GubbinsGuidebook::get_problems() {
	ensure_loaded();
	godot::PackedStringArray lines;
	for (const diagnose::LoadProblem &problem : problems_) {
		lines.push_back(string_of(problem.message()));
	}
	return lines;
}

GubbinsVerifySource::Clause GubbinsGuidebook::verify_clause(const godot::StringName &guidance_id) {
	ensure_loaded();
	const godot::Ref<GubbinsGuidance> *found = find(guidance_id);
	if (found == nullptr) {
		return Clause{};
	}
	return Clause{ true, (*found)->get_verify().strip_edges() };
}

} // namespace gubbins
