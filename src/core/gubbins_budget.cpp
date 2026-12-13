#include "core/gubbins_budget.h"

#include <cmath>
#include <limits>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>

namespace gubbins {

namespace {

/// The number `figure` holds in `budgets` (a tier's Dictionary), or NAN.
double budget_in(const godot::Variant &budgets, const godot::StringName &figure) {
	if (budgets.get_type() != godot::Variant::DICTIONARY) {
		return std::numeric_limits<double>::quiet_NaN();
	}
	const godot::Variant held = static_cast<godot::Dictionary>(budgets).get(figure, godot::Variant());
	const godot::Variant::Type type = held.get_type();
	if (type != godot::Variant::FLOAT && type != godot::Variant::INT) {
		return std::numeric_limits<double>::quiet_NaN();
	}
	return static_cast<double>(held);
}

} // namespace

void GubbinsBudget::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("set_tiers", "tiers"), &GubbinsBudget::set_tiers);
	ClassDB::bind_method(D_METHOD("get_tiers"), &GubbinsBudget::get_tiers);
	ClassDB::bind_method(D_METHOD("set_warning_share", "share"), &GubbinsBudget::set_warning_share);
	ClassDB::bind_method(D_METHOD("get_warning_share"), &GubbinsBudget::get_warning_share);
	ClassDB::bind_method(D_METHOD("get_budget", "figure", "tier"), &GubbinsBudget::get_budget);
	ClassDB::bind_method(D_METHOD("band_of", "value", "budget", "higher_is_worse"), &GubbinsBudget::band_of);

	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "tiers", godot::PROPERTY_HINT_DICTIONARY_TYPE,
						 "StringName;Dictionary"),
			"set_tiers", "get_tiers");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "warning_share", godot::PROPERTY_HINT_RANGE, "0.05,1,0.01"),
			"set_warning_share", "get_warning_share");

	BIND_ENUM_CONSTANT(BAND_NONE);
	BIND_ENUM_CONSTANT(BAND_GOOD);
	BIND_ENUM_CONSTANT(BAND_WARNING);
	BIND_ENUM_CONSTANT(BAND_BAD);
}

void GubbinsBudget::set_tiers(const godot::Dictionary &tiers) {
	tiers_ = tiers;
	emit_changed();
}

void GubbinsBudget::set_warning_share(double share) {
	ERR_FAIL_COND_MSG(!(share > 0.0 && share <= 1.0), "GubbinsBudget: the warning share must be above 0 and at most 1.");
	warning_share_ = share;
	emit_changed();
}

double GubbinsBudget::get_budget(const godot::StringName &figure, const godot::StringName &tier) const {
	const double at_tier = budget_in(tiers_.get(tier, godot::Variant()), figure);
	if (!std::isnan(at_tier)) {
		return at_tier;
	}
	return budget_in(tiers_.get(godot::StringName(DEFAULT_TIER), godot::Variant()), figure);
}

GubbinsBudget::Band GubbinsBudget::band_of(double value, double budget, bool higher_is_worse) const {
	return static_cast<Band>(logic::band_of(value, budget, warning_share_, higher_is_worse));
}

} // namespace gubbins
