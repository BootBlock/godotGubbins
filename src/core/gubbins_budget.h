#pragma once

#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include "core/logic/bands.h"

namespace gubbins {

/// The budgets a game holds its figures to, for each graphics tier, and the share of a budget at which a figure turns
/// from good to warning. A figure's budget is read from its tier, then from the tier `default`; a figure with neither
/// has no budget and is shown unbanded. The shipped default is `addons/gubbins/budgets/default.tres`, which the default
/// host reads; a game passes its own through its host (`GubbinsHost.budgets`, or by overriding `_budget`).
class GubbinsBudget : public godot::Resource {
	GDCLASS(GubbinsBudget, godot::Resource)

protected:
	static void _bind_methods();

public:
	/// The tier every other tier falls back to.
	static constexpr const char *DEFAULT_TIER = "default";
	static constexpr double DEFAULT_WARNING_SHARE = 0.85;

	/// Bands a figure is shown in against its budget.
	enum Band {
		BAND_NONE = static_cast<int>(logic::Band::NONE), ///< No budget, or no value: shown unbanded.
		BAND_GOOD = static_cast<int>(logic::Band::GOOD),
		BAND_WARNING = static_cast<int>(logic::Band::WARNING),
		BAND_BAD = static_cast<int>(logic::Band::BAD),
	};

	/// Each tier (a `StringName`) to its budgets: a `Dictionary` of figure (a `StringName`) to a number.
	void set_tiers(const godot::Dictionary &tiers);
	godot::Dictionary get_tiers() const { return tiers_; }

	/// The share of a budget (above 0, at most 1) past which a figure is shown as a warning rather than good.
	void set_warning_share(double share);
	double get_warning_share() const { return warning_share_; }

	/// The budget of `figure` at `tier`, then at the tier `default`, or NAN for none.
	double get_budget(const godot::StringName &figure, const godot::StringName &tier) const;

	/// The band of `value` against `budget`, with this budget's warning share; `higher_is_worse` is false for a figure
	/// where more is better (frames a second).
	Band band_of(double value, double budget, bool higher_is_worse) const;

private:
	godot::Dictionary tiers_;
	double warning_share_ = DEFAULT_WARNING_SHARE;
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsBudget::Band);
