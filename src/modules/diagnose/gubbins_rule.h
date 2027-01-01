#pragma once

#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include "modules/diagnose/logic/rule_engine.h"

namespace gubbins {

/// One rule of the rules engine, a text resource: what it is (`id`, `version`, `title`, `area`), where it applies
/// (`renderers`, `platforms`, `min_engine` and `max_engine`), when it fires (`trigger`, an expression of the trigger
/// language over metric ids, with an optional `for` sustain window), how much its finding matters (`severity`) and
/// costs (`cost`, an expression giving its excess over the budget in milliseconds, which ranks the findings), what it
/// captures when it fires (`evidence`, metric ids) and the guidance that explains it (`guidance_id`).
///
/// A rule pack is a folder of these. The trigger and the cost are compiled once when a diagnosis loads its rules; a
/// fault fails the rule at load with its id, the field and the column, never at run time.
class GubbinsRule : public godot::Resource {
	GDCLASS(GubbinsRule, godot::Resource)

protected:
	static void _bind_methods();

public:
	/// How much a finding matters, least first. The same order as `diagnose::Severity`.
	enum Severity {
		SEVERITY_INFO,
		SEVERITY_WARNING,
		SEVERITY_CRITICAL,
	};

	void set_id(const godot::String &id) { id_ = id; }
	godot::String get_id() const { return id_; }
	void set_version(int32_t version) { version_ = version; }
	int32_t get_version() const { return version_; }
	void set_title(const godot::StringName &key) { title_ = key; }
	godot::StringName get_title() const { return title_; }
	void set_area(const godot::StringName &area) { area_ = area; }
	godot::StringName get_area() const { return area_; }
	void set_renderers(const godot::PackedStringArray &renderers) { renderers_ = renderers; }
	godot::PackedStringArray get_renderers() const { return renderers_; }
	void set_platforms(const godot::PackedStringArray &platforms) { platforms_ = platforms; }
	godot::PackedStringArray get_platforms() const { return platforms_; }
	void set_min_engine(const godot::String &version) { min_engine_ = version; }
	godot::String get_min_engine() const { return min_engine_; }
	void set_max_engine(const godot::String &version) { max_engine_ = version; }
	godot::String get_max_engine() const { return max_engine_; }
	void set_trigger(const godot::String &trigger) { trigger_ = trigger; }
	godot::String get_trigger() const { return trigger_; }
	void set_severity(Severity severity) { severity_ = severity; }
	Severity get_severity() const { return severity_; }
	void set_cost(const godot::String &cost) { cost_ = cost; }
	godot::String get_cost() const { return cost_; }
	/// Whether a finding never takes time of the frame, as a leak does not: its cost is written as 0. A cost that is
	/// worked out can be 0 for a moment.
	bool costs_no_frame_time() const { return cost_.strip_edges() == "0"; }
	/// Whether the cost is what a value takes over its budget: its expression names one. Any other cost is a whole time.
	bool costs_over_budget() const { return cost_.contains("budget."); }
	void set_evidence(const godot::PackedStringArray &evidence) { evidence_ = evidence; }
	godot::PackedStringArray get_evidence() const { return evidence_; }
	void set_guidance_id(const godot::StringName &id) { guidance_id_ = id; }
	godot::StringName get_guidance_id() const { return guidance_id_; }
	void set_enabled(bool enabled) { enabled_ = enabled; }
	bool get_enabled() const { return enabled_; }

	/// The rule as the rules engine takes it.
	diagnose::RuleSpec to_spec() const;

private:
	godot::String id_;
	int32_t version_ = 1;
	godot::StringName title_;
	godot::StringName area_;
	godot::PackedStringArray renderers_;
	godot::PackedStringArray platforms_;
	godot::String min_engine_;
	godot::String max_engine_;
	godot::String trigger_;
	Severity severity_ = SEVERITY_WARNING;
	godot::String cost_;
	godot::PackedStringArray evidence_;
	godot::StringName guidance_id_;
	bool enabled_ = true;
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsRule::Severity);
