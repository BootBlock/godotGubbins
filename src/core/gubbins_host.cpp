#include "core/gubbins_host.h"

#include <cmath>
#include <cstddef>
#include <limits>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/translation_server.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/changed_signal.h"
#include "core/gubbins_machine_memory.h"
#include "core/gubbins_ui_theme.h"
#include "core/load_resource.h"
#include "core/logic/frame_budget.h"
#include "core/logic/frame_cap.h"
#include "core/text.h"

namespace gubbins {

godot::Ref<GubbinsHost> GubbinsHost::installed_;

void GubbinsHost::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	GDVIRTUAL_BIND(_colour, "role");
	GDVIRTUAL_BIND(_show_tooltip, "text", "rect");
	GDVIRTUAL_BIND(_hide_tooltip);
	GDVIRTUAL_BIND(_translate, "key");
	GDVIRTUAL_BIND(_budget, "figure", "tier");
	GDVIRTUAL_BIND(_tier_name);
	GDVIRTUAL_BIND(_memory_pressure);
	GDVIRTUAL_BIND(_frame_cap_ms);
	GDVIRTUAL_BIND(_frame_cap_name);
	GDVIRTUAL_BIND(_suite_theme);

	ClassDB::bind_method(D_METHOD("colour", "role"), &GubbinsHost::colour);
	ClassDB::bind_method(D_METHOD("show_tooltip", "text", "rect"), &GubbinsHost::show_tooltip);
	ClassDB::bind_method(D_METHOD("hide_tooltip"), &GubbinsHost::hide_tooltip);
	ClassDB::bind_method(D_METHOD("translate", "key"), &GubbinsHost::translate);
	ClassDB::bind_method(D_METHOD("budget", "figure", "tier"), &GubbinsHost::budget);
	ClassDB::bind_method(D_METHOD("tier_name"), &GubbinsHost::tier_name);
	ClassDB::bind_method(D_METHOD("memory_pressure"), &GubbinsHost::memory_pressure);
	ClassDB::bind_method(D_METHOD("frame_cap_ms"), &GubbinsHost::frame_cap_ms);
	ClassDB::bind_method(D_METHOD("frame_cap_name"), &GubbinsHost::frame_cap_name);
	ClassDB::bind_method(D_METHOD("suite_theme"), &GubbinsHost::suite_theme);
	ClassDB::bind_method(D_METHOD("get_default_ui_theme"), &GubbinsHost::get_default_ui_theme);
	ClassDB::bind_method(D_METHOD("set_ui_theme", "theme"), &GubbinsHost::set_ui_theme);
	ClassDB::bind_method(D_METHOD("get_ui_theme"), &GubbinsHost::get_ui_theme);
	ClassDB::bind_method(D_METHOD("set_use_project_theme", "use"), &GubbinsHost::set_use_project_theme);
	ClassDB::bind_method(D_METHOD("get_use_project_theme"), &GubbinsHost::get_use_project_theme);
	ClassDB::bind_method(D_METHOD("set_motion", "motion"), &GubbinsHost::set_motion);
	ClassDB::bind_method(D_METHOD("get_motion"), &GubbinsHost::get_motion);
	ClassDB::bind_method(D_METHOD("is_motion_reduced"), &GubbinsHost::is_motion_reduced);
	ClassDB::bind_method(D_METHOD("band_of", "figure", "value", "higher_is_worse"), &GubbinsHost::band_of);
	ClassDB::bind_method(D_METHOD("set_palette", "palette"), &GubbinsHost::set_palette);
	ClassDB::bind_method(D_METHOD("get_palette"), &GubbinsHost::get_palette);
	ClassDB::bind_method(D_METHOD("set_budgets", "budgets"), &GubbinsHost::set_budgets);
	ClassDB::bind_method(D_METHOD("get_budgets"), &GubbinsHost::get_budgets);
	ClassDB::bind_method(D_METHOD("notify_changed"), &GubbinsHost::notify_changed);
	ClassDB::bind_static_method("GubbinsHost", D_METHOD("install", "host"), &GubbinsHost::install);
	ClassDB::bind_static_method("GubbinsHost", D_METHOD("get_installed"), &GubbinsHost::get_installed);

	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::OBJECT, "palette", godot::PROPERTY_HINT_RESOURCE_TYPE,
						 "GubbinsPalette"),
			"set_palette", "get_palette");
	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::OBJECT, "budgets", godot::PROPERTY_HINT_RESOURCE_TYPE,
						 "GubbinsBudget"),
			"set_budgets", "get_budgets");
	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::OBJECT, "ui_theme", godot::PROPERTY_HINT_RESOURCE_TYPE, "Theme"),
			"set_ui_theme", "get_ui_theme");
	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::BOOL, "use_project_theme"), "set_use_project_theme",
			"get_use_project_theme");
	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::INT, "motion", godot::PROPERTY_HINT_ENUM, "System,Full,Reduced"),
			"set_motion", "get_motion");
	BIND_ENUM_CONSTANT(MOTION_SYSTEM);
	BIND_ENUM_CONSTANT(MOTION_FULL);
	BIND_ENUM_CONSTANT(MOTION_REDUCED);
	ADD_SIGNAL(godot::MethodInfo("changed"));
}

godot::Color GubbinsHost::colour(const godot::StringName &role) const {
	godot::Color result;
	if (GDVIRTUAL_CALL(_colour, role, result)) {
		return result;
	}
	return palette_.is_valid() ? palette_->get_colour(role) : GubbinsPalette::default_colour(role);
}

std::array<godot::Color, ROLE_MAX> GubbinsHost::role_colours() const {
	std::array<godot::Color, ROLE_MAX> colours{};
	for (std::size_t role = 0; role < ROLE_MAX; ++role) {
		colours[role] = colour(string_of(DEFAULT_PALETTE[role].role));
	}
	return colours;
}

godot::Ref<godot::Theme> GubbinsHost::suite_theme() const {
	godot::Ref<godot::Theme> result;
	if (GDVIRTUAL_CALL(_suite_theme, result)) {
		return result;
	}
	if (ui_theme_.is_valid()) {
		return ui_theme_;
	}
	return use_project_theme_ ? godot::Ref<godot::Theme>() : get_default_ui_theme();
}

godot::Ref<godot::Theme> GubbinsHost::get_default_ui_theme() const {
	if (!default_ui_theme_painted_) {
		default_ui_theme_painted_ = true;
		default_ui_theme_ = GubbinsUiTheme::paint(load_if_exists<godot::Theme>(GubbinsUiTheme::DEFAULT_PATH),
				godot::Ref<GubbinsHost>(const_cast<GubbinsHost *>(this)));
		if (default_ui_theme_.is_valid()) {
			default_ui_theme_->set_meta(GubbinsUiTheme::SHIPPED_META, true);
		}
	}
	return default_ui_theme_;
}

void GubbinsHost::set_ui_theme(const godot::Ref<godot::Theme> &theme) {
	if (theme != ui_theme_) {
		ui_theme_ = theme;
		notify_changed();
	}
}

void GubbinsHost::set_use_project_theme(bool use) {
	if (use != use_project_theme_) {
		use_project_theme_ = use;
		notify_changed();
	}
}

void GubbinsHost::set_motion(Motion motion) {
	if (motion != motion_) {
		motion_ = motion;
		notify_changed();
	}
}

bool GubbinsHost::is_motion_reduced() const {
	if (motion_ != MOTION_SYSTEM) {
		return motion_ == MOTION_REDUCED;
	}
	// 1 when the system asks for less animation; 0 when it does not, -1 where it cannot say (full motion then).
	const godot::DisplayServer *server = godot::DisplayServer::get_singleton();
	return server != nullptr && server->accessibility_should_reduce_animation() == 1;
}

bool GubbinsHost::show_tooltip(const godot::String &text, const godot::Rect2 &rect) const {
	bool shown = false;
	return GDVIRTUAL_CALL(_show_tooltip, text, rect, shown) && shown;
}

void GubbinsHost::hide_tooltip() const {
	GDVIRTUAL_CALL(_hide_tooltip);
}

godot::String GubbinsHost::translate(const godot::StringName &key) const {
	godot::String result;
	if (GDVIRTUAL_CALL(_translate, key, result)) {
		return result;
	}
	return godot::TranslationServer::get_singleton()->translate(key);
}

godot::String GubbinsHost::translate_filled(const godot::StringName &key,
		std::initializer_list<Placeholder> values) const {
	godot::Dictionary named;
	for (const auto &[name, value] : values) {
		named[name] = value;
	}
	return translate(key).format(named);
}

namespace {

/// The budgets of the machine's free memory, as the figures name them.
constexpr const char *PHYSICAL_FREE_BUDGET = "machine_physical_free_bytes";
constexpr const char *COMMIT_FREE_BUDGET = "machine_commit_free_bytes";

} // namespace

double GubbinsHost::own_budget(const godot::StringName &figure, const godot::StringName &tier) const {
	double result = 0.0;
	if (GDVIRTUAL_CALL(_budget, figure, tier, result)) {
		return result;
	}
	const godot::Ref<GubbinsBudget> budgets = get_budgets();
	const auto limit_of = [&](const godot::StringName &name) {
		return budgets.is_valid() ? budgets->get_budget(name, tier) : std::numeric_limits<double>::quiet_NaN();
	};
	// While a headset's session runs, its refresh is the frame's budget, and the frame's parts follow it.
	return logic::budget_in_force(
			limit_of(figure), [&] { return utf8_of(godot::String(figure)); }, [&] { return limit_of("frame_ms"); });
}

double GubbinsHost::budget(const godot::StringName &figure, const godot::StringName &tier) const {
	const double own = own_budget(figure, tier);
	// A machine that runs out of memory is no matter of taste: a project whose budgets do not name it has the default.
	if (std::isnan(own) && (figure == godot::StringName(PHYSICAL_FREE_BUDGET) || figure == godot::StringName(COMMIT_FREE_BUDGET))) {
		return static_cast<double>(logic::DEFAULT_FREE_FLOOR);
	}
	return own;
}

GubbinsBudget::Band GubbinsHost::band_of(const godot::StringName &figure, double value, bool higher_is_worse) const {
	if (figure.is_empty()) {
		return GubbinsBudget::BAND_NONE;
	}
	const double limit = budget(figure, tier_name());
	return static_cast<GubbinsBudget::Band>(logic::band_of(value, limit, warning_share(), higher_is_worse));
}

double GubbinsHost::warning_share() const {
	const godot::Ref<GubbinsBudget> budgets = get_budgets();
	return budgets.is_valid() ? budgets->get_warning_share() : GubbinsBudget::DEFAULT_WARNING_SHARE;
}

void GubbinsHost::set_palette(const godot::Ref<GubbinsPalette> &palette) {
	if (rebind_changed(palette_, palette, callable_mp(this, &GubbinsHost::notify_changed), true)) {
		notify_changed();
	}
}

void GubbinsHost::set_budgets(const godot::Ref<GubbinsBudget> &budgets) {
	budgets_loaded_ = true;
	if (rebind_changed(budgets_, budgets, callable_mp(this, &GubbinsHost::notify_changed), true)) {
		notify_changed();
	}
}

godot::Ref<GubbinsBudget> GubbinsHost::get_budgets() const {
	if (!budgets_loaded_) {
		budgets_loaded_ = true;
		budgets_ = load_if_exists<GubbinsBudget>(DEFAULT_BUDGETS_PATH);
		// An edit of the shipped budgets at run time is relayed like one of a host's own.
		listen_to_changed(budgets_, callable_mp(const_cast<GubbinsHost *>(this), &GubbinsHost::notify_changed), true);
	}
	return budgets_;
}

void GubbinsHost::notify_changed() {
	// The shipped theme was painted from the colours that may have changed: it is painted again at the next ask.
	default_ui_theme_.unref();
	default_ui_theme_painted_ = false;
	emit_signal("changed");
}

godot::StringName GubbinsHost::tier_name() const {
	godot::StringName result;
	if (GDVIRTUAL_CALL(_tier_name, result)) {
		return result;
	}
	return godot::StringName("default");
}

godot::Dictionary GubbinsHost::memory_pressure() const {
	godot::Dictionary result;
	if (GDVIRTUAL_CALL(_memory_pressure, result)) {
		return result;
	}
	const godot::StringName tier = tier_name();
	const logic::MemoryShortage shortage = GubbinsMachineMemory::reading().shortage(
			budget(PHYSICAL_FREE_BUDGET, tier), budget(COMMIT_FREE_BUDGET, tier));
	result["system_shortfall"] = shortage.shortfall;
	if (shortage.shortfall > 0) {
		result["available_bytes"] = shortage.free;
	}
	return result;
}

namespace {

/// The engine's own caps. The screen is asked for nothing while a headset shows the game.
logic::FrameCaps engine_caps() {
	return logic::caps_in_force(godot::Engine::get_singleton()->get_max_fps(), [] {
		godot::DisplayServer *display = godot::DisplayServer::get_singleton();
		const bool synchronised = display->window_get_vsync_mode() != godot::DisplayServer::VSYNC_DISABLED;
		return synchronised ? static_cast<double>(display->screen_get_refresh_rate()) : 0.0;
	});
}

} // namespace

double GubbinsHost::frame_cap_ms() const {
	double result = 0.0;
	if (GDVIRTUAL_CALL(_frame_cap_ms, result)) {
		return result;
	}
	return engine_caps().shortest_ms();
}

godot::String GubbinsHost::frame_cap_name() const {
	godot::String result;
	if (GDVIRTUAL_CALL(_frame_cap_name, result)) {
		return result;
	}
	switch (logic::frame_holder(engine_caps())) {
		case logic::FrameHolder::HEADSET:
			return translate("the headset");
		case logic::FrameHolder::SCREEN:
			return translate("VSync");
		case logic::FrameHolder::FPS_CAP:
			break;
	}
	return translate("the frame cap");
}

void GubbinsHost::install(const godot::Ref<GubbinsHost> &host) {
	installed_ = host;
}

godot::Ref<GubbinsHost> GubbinsHost::get_installed() {
	if (installed_.is_null()) {
		installed_.instantiate();
	}
	return installed_;
}

void GubbinsHost::free_installed() {
	installed_.unref();
}

} // namespace gubbins
