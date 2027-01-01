#pragma once

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "modules/diagnose/gubbins_rule.h"

namespace gubbins {

/// What a rule found: its rule, its severity (after the project's overrides), what it costs (its excess over the
/// budget, in milliseconds, kept current while it stands), the evidence captured when it was raised (metric id to
/// value) and the "Bound by" verdict then, when it was raised, whether and when it resolved, and whether and when its
/// fix was verified (its guidance's verify clause held for its sustain window after it resolved). A diagnosis makes
/// one each time a rule's finding is raised and hands it to `finding_raised`; it is the same object
/// `finding_resolved` and `finding_verified` hand on later, and it is never raised again (a rule raised once more
/// makes a new one, and the old one is then never verified).
class GubbinsFinding : public godot::RefCounted {
	GDCLASS(GubbinsFinding, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// A number that no other finding of this run of the game has, from 1 in the order in which they were raised.
	int64_t get_number() const { return number_; }
	/// The number of the newest finding, or 0 before the first.
	static int64_t newest_number() { return last_number_; }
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
	/// The "Bound by" verdict as it was raised, or empty where the diagnosis read none.
	godot::String get_verdict() const { return verdict_; }
	/// The places in the project that its evidence came from as it was raised, a line each, or none where none is known.
	godot::PackedStringArray get_places() const { return places_; }
	bool is_verified() const { return verified_; }
	/// When its fix was verified, or -1 before.
	int64_t get_verified_usec() const { return verified_usec_; }

	/// Native: makes the finding of `rule_id` raised at `raised_usec`.
	static godot::Ref<GubbinsFinding> raised(const godot::String &rule_id, const godot::Ref<GubbinsRule> &rule,
			GubbinsRule::Severity severity, double cost_ms, const godot::Dictionary &evidence, const godot::String &verdict,
			const godot::PackedStringArray &places, int64_t raised_usec);
	void set_cost_ms(double cost_ms) { cost_ms_ = cost_ms; }
	void resolve(int64_t resolved_usec);
	void verify(int64_t verified_usec);

private:
	static inline int64_t last_number_ = 0;
	int64_t number_ = 0;
	godot::String rule_id_;
	godot::Ref<GubbinsRule> rule_;
	GubbinsRule::Severity severity_ = GubbinsRule::SEVERITY_WARNING;
	double cost_ms_ = 0.0;
	godot::Dictionary evidence_;
	int64_t raised_usec_ = 0;
	bool resolved_ = false;
	int64_t resolved_usec_ = -1;
	godot::String verdict_;
	godot::PackedStringArray places_;
	bool verified_ = false;
	int64_t verified_usec_ = -1;
};

} // namespace gubbins
