#pragma once

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include "modules/diagnose/gubbins_rule.h"

namespace gubbins {

/// What a rule found: its rule, its severity (after the project's overrides), what it costs (its excess over the
/// budget, in milliseconds, kept current while it stands), the evidence captured when it was raised (metric id to
/// value), when it was raised, and whether and when it resolved. A diagnosis makes one each time a rule's finding is
/// raised and hands it to `finding_raised`; it is the same object `finding_resolved` hands on later, and it is never
/// raised again (a rule raised once more makes a new one).
class GubbinsFinding : public godot::RefCounted {
	GDCLASS(GubbinsFinding, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	godot::String get_rule_id() const { return rule_id_; }
	/// The rule's resource, or null for one given by an engine-free caller.
	godot::Ref<GubbinsRule> get_rule() const { return rule_; }
	GubbinsRule::Severity get_severity() const { return severity_; }
	/// What it costs, in milliseconds (NAN for a rule with no cost, or an unmeasured one).
	double get_cost_ms() const { return cost_ms_; }
	godot::Dictionary get_evidence() const { return evidence_; }
	int64_t get_raised_usec() const { return raised_usec_; }
	bool is_resolved() const { return resolved_; }
	/// When it resolved, or -1 while it stands.
	int64_t get_resolved_usec() const { return resolved_usec_; }

	/// Native: makes the finding of `rule_id` raised at `raised_usec`.
	static godot::Ref<GubbinsFinding> raised(const godot::String &rule_id, const godot::Ref<GubbinsRule> &rule,
			GubbinsRule::Severity severity, double cost_ms, const godot::Dictionary &evidence, int64_t raised_usec);
	void set_cost_ms(double cost_ms) { cost_ms_ = cost_ms; }
	void resolve(int64_t resolved_usec);

private:
	godot::String rule_id_;
	godot::Ref<GubbinsRule> rule_;
	GubbinsRule::Severity severity_ = GubbinsRule::SEVERITY_WARNING;
	double cost_ms_ = 0.0;
	godot::Dictionary evidence_;
	int64_t raised_usec_ = 0;
	bool resolved_ = false;
	int64_t resolved_usec_ = -1;
};

} // namespace gubbins
