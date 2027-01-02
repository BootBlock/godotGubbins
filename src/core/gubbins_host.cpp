#include "core/gubbins_host.h"

#include <cmath>
#include <cstddef>
#include <limits>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/translation_server.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/changed_signal.h"
#include "core/gubbins_machine_memory.h"
#include "core/gubbins_ui_theme.h"
#include "core/load_resource.h"
#include "core/logic/frame_budget.h"
#include "core/logic/frame_cap.h"
#include "core/logic/pace.h"
#include "core/platform/screen_rate.h"
#include "core/text.h"

namespace gubbins {

godot::Ref<GubbinsHost> GubbinsHost::installed_;

void GubbinsHost::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	GDVIRTUAL_BIND(_translate, "key");
	GDVIRTUAL_BIND(_budget, "figure", "tier");
	GDVIRTUAL_BIND(_tier_name);
	GDVIRTUAL_BIND(_memory_pressure);
	GDVIRTUAL_BIND(_frame_cap_ms);
	GDVIRTUAL_BIND(_frame_cap_name);
	GDVIRTUAL_BIND(_measures_play);

	ClassDB::bind_method(D_METHOD("colour", "role"), &GubbinsHost::colour);
	ClassDB::bind_method(D_METHOD("show_tooltip", "text", "rect"), &GubbinsHost::show_tooltip);
	ClassDB::bind_method(D_METHOD("hide_tooltip"), &GubbinsHost::hide_tooltip);
	ClassDB::bind_method(D_METHOD("translate", "key"), &GubbinsHost::translate);
	ClassDB::bind_method(D_METHOD("budget", "figure", "tier"), &GubbinsHost::budget);
	ClassDB::bind_method(D_METHOD("tier_name"), &GubbinsHost::tier_name);
	ClassDB::bind_method(D_METHOD("memory_pressure"), &GubbinsHost::memory_pressure);
	ClassDB::bind_method(D_METHOD("frame_cap_ms"), &GubbinsHost::frame_cap_ms);
	ClassDB::bind_method(D_METHOD("measures_play"), &GubbinsHost::measures_play);
	ClassDB::bind_method(D_METHOD("frame_cap_name"), &GubbinsHost::frame_cap_name);
	ClassDB::bind_method(D_METHOD("suite_theme"), &GubbinsHost::suite_theme);
	ClassDB::bind_method(D_METHOD("get_default_ui_theme"), &GubbinsHost::get_default_ui_theme);
	ClassDB::bind_static_method("GubbinsHost", D_METHOD("get_colour_roles"), &GubbinsHost::get_colour_roles);
	ClassDB::bind_method(D_METHOD("set_colour_scheme", "scheme"), &GubbinsHost::set_colour_scheme);
	ClassDB::bind_method(D_METHOD("get_colour_scheme"), &GubbinsHost::get_colour_scheme);
	ClassDB::bind_method(D_METHOD("set_ui_theme", "theme"), &GubbinsHost::set_ui_theme);
	ClassDB::bind_method(D_METHOD("set_use_project_theme", "use"), &GubbinsHost::set_use_project_theme);
	ClassDB::bind_method(D_METHOD("set_motion", "motion"), &GubbinsHost::set_motion);
	ClassDB::bind_method(D_METHOD("get_motion"), &GubbinsHost::get_motion);
	ClassDB::bind_method(D_METHOD("is_motion_reduced"), &GubbinsHost::is_motion_reduced);
	ClassDB::bind_method(D_METHOD("band_of", "figure", "value", "higher_is_worse"), &GubbinsHost::band_of);
	ClassDB::bind_method(D_METHOD("set_palette", "palette"), &GubbinsHost::set_palette);
	ClassDB::bind_method(D_METHOD("get_palette"), &GubbinsHost::get_palette);
	ClassDB::bind_method(D_METHOD("get_ui_theme"), &GubbinsHost::get_ui_theme);
	ClassDB::bind_method(D_METHOD("get_use_project_theme"), &GubbinsHost::get_use_project_theme);
	ClassDB::bind_method(D_METHOD("set_budgets", "budgets"), &GubbinsHost::set_budgets);
	ClassDB::bind_method(D_METHOD("get_budgets"), &GubbinsHost::get_budgets);
	ClassDB::bind_method(D_METHOD("notify_changed"), &GubbinsHost::notify_changed);
	ClassDB::bind_static_method("GubbinsHost", D_METHOD("install", "host"), &GubbinsHost::install);
	ClassDB::bind_static_method("GubbinsHost", D_METHOD("get_installed"), &GubbinsHost::get_installed);

	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::INT, "colour_scheme", godot::PROPERTY_HINT_ENUM,
						 "Dark,Light,High contrast"),
			"set_colour_scheme", "get_colour_scheme");
	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::OBJECT, "budgets", godot::PROPERTY_HINT_RESOURCE_TYPE,
						 "GubbinsBudget"),
			"set_budgets", "get_budgets");
	// The options that are gone still take a value, to say so. Without them, the game's script would not compile.
	const std::uint32_t gone = godot::PROPERTY_USAGE_NIL_IS_VARIANT;
	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::NIL, "palette", godot::PROPERTY_HINT_NONE, "", gone), "set_palette", "get_palette");
	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::NIL, "ui_theme", godot::PROPERTY_HINT_NONE, "", gone), "set_ui_theme", "get_ui_theme");
	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::BOOL, "use_project_theme", godot::PROPERTY_HINT_NONE, "", godot::PROPERTY_USAGE_NONE),
			"set_use_project_theme", "get_use_project_theme");
	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::INT, "motion", godot::PROPERTY_HINT_ENUM, "System,Full,Reduced"),
			"set_motion", "get_motion");
	BIND_ENUM_CONSTANT(SCHEME_DARK);
	BIND_ENUM_CONSTANT(SCHEME_LIGHT);
	BIND_ENUM_CONSTANT(SCHEME_HIGH_CONTRAST);
	BIND_ENUM_CONSTANT(MOTION_SYSTEM);
	BIND_ENUM_CONSTANT(MOTION_FULL);
	BIND_ENUM_CONSTANT(MOTION_REDUCED);
	ADD_SIGNAL(godot::MethodInfo("changed"));
}

namespace {

static_assert(PALETTES.size() == GubbinsHost::SCHEME_MAX);

godot::Color colour_from(const PaletteEntry &entry) {
	return { entry.r, entry.g, entry.b, entry.a };
}

} // namespace

godot::Color GubbinsHost::colour(const godot::StringName &role) const {
	return colour_from(colour_of(chosen_palette(), utf8_of(role)));
}

godot::PackedStringArray GubbinsHost::get_colour_roles() {
	godot::PackedStringArray roles;
	for (const PaletteEntry &entry : PALETTES[SCHEME_DARK]) {
		roles.push_back(string_of(entry.role));
	}
	return roles;
}

std::array<godot::Color, ROLE_MAX> GubbinsHost::role_colours() const {
	std::array<godot::Color, ROLE_MAX> colours{};
	for (std::size_t role = 0; role < ROLE_MAX; ++role) {
		colours[role] = colour_from(chosen_palette()[role]);
	}
	return colours;
}

godot::Ref<godot::Theme> GubbinsHost::suite_theme() const {
	if (!is_theme_painted_) {
		is_theme_painted_ = true;
		theme_ = GubbinsUiTheme::paint(load_if_exists<godot::Theme>(GubbinsUiTheme::PATH),
				godot::Ref<GubbinsHost>(const_cast<GubbinsHost *>(this)));
		if (theme_.is_valid()) {
			theme_->set_meta(GubbinsUiTheme::SHIPPED_META, true);
		}
	}
	return theme_;
}

void GubbinsHost::set_palette(const godot::Variant &) {
	GubbinsUiTheme::warn_gone("GubbinsHost.palette");
}

void GubbinsHost::set_ui_theme(const godot::Variant &) {
	GubbinsUiTheme::warn_gone("GubbinsHost.ui_theme");
}

void GubbinsHost::set_use_project_theme(const godot::Variant &) {
	GubbinsUiTheme::warn_gone("GubbinsHost.use_project_theme");
}

godot::Variant GubbinsHost::get_palette() const {
	GubbinsUiTheme::warn_gone("GubbinsHost.palette");
	return {};
}

godot::Variant GubbinsHost::get_ui_theme() const {
	GubbinsUiTheme::warn_gone("GubbinsHost.ui_theme");
	return {};
}

bool GubbinsHost::get_use_project_theme() const {
	GubbinsUiTheme::warn_gone("GubbinsHost.use_project_theme");
	return false;
}

void GubbinsHost::set_colour_scheme(ColourScheme scheme) {
	if (scheme != colour_scheme_ && scheme >= SCHEME_DARK && scheme < SCHEME_MAX) {
		colour_scheme_ = scheme;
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

bool GubbinsHost::show_tooltip(const godot::String &, const godot::Rect2 &) const {
	GubbinsUiTheme::warn_gone("GubbinsHost.show_tooltip");
	return false;
}

void GubbinsHost::hide_tooltip() const {
	GubbinsUiTheme::warn_gone("GubbinsHost.hide_tooltip");
}

godot::Ref<godot::Theme> GubbinsHost::get_default_ui_theme() const {
	GubbinsUiTheme::warn_gone("GubbinsHost.get_default_ui_theme");
	return suite_theme();
}

godot::Ref<GubbinsHost> GubbinsHost::in_source_language() {
	godot::Ref<GubbinsHost> host;
	host.instantiate();
	host->is_translating_ = false;
	return host;
}

godot::String GubbinsHost::translate(const godot::StringName &key) const {
	if (!is_translating_) {
		return key;
	}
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
	// The theme was painted from the colours that may have changed: it is painted again at the next ask.
	theme_.unref();
	is_theme_painted_ = false;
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

std::int64_t now_usec() {
	return static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec());
}

/// With the mailbox, a game draws as fast as it can and the screen takes the newest frame.
bool screen_holds_frames() {
	const godot::DisplayServer::VSyncMode mode = godot::DisplayServer::get_singleton()->window_get_vsync_mode();
	return mode != godot::DisplayServer::VSYNC_DISABLED && mode != godot::DisplayServer::VSYNC_MAILBOX;
}

/// The engine's own caps. The screen is asked for nothing while a headset shows the game.
logic::FrameCaps engine_caps() {
	return logic::caps_in_force(godot::Engine::get_singleton()->get_max_fps(), [] { return screen_holds_frames() ? screen_rate::hz(now_usec()) : 0.0; });
}

} // namespace

bool GubbinsHost::measures_play() const {
	bool result = true;
	GDVIRTUAL_CALL(_measures_play, result);
	return result;
}

double GubbinsHost::frame_cap_ms() const {
	double result = 0.0;
	if (GDVIRTUAL_CALL(_frame_cap_ms, result)) {
		return result;
	}
	return engine_caps().shortest_ms();
}

logic::Pace GubbinsHost::pace() const {
	const logic::FrameCaps caps = engine_caps();
	const double engine_ms = caps.shortest_ms();
	double cap_ms = engine_ms;
	// A host can name a cap of its own, such as a limiter between two frames. Then the screen is not what the game waits for.
	GDVIRTUAL_CALL(_frame_cap_ms, cap_ms);
	const bool is_drawn_wait = logic::frame_holder(caps) != logic::FrameHolder::FPS_CAP && logic::within_cap(cap_ms, engine_ms);
	constexpr double NOT_TIMED = std::numeric_limits<double>::quiet_NaN();
	return { .mean_frame_ms = NOT_TIMED, .cap_ms = cap_ms, .slowest_ms = NOT_TIMED, .waits_in_draw = is_drawn_wait };
}

bool GubbinsHost::knows_screen_since(std::int64_t usec) {
	return logic::headset_interval_ms() > 0.0 || !screen_holds_frames() || screen_rate::is_known_since(usec, now_usec());
}

void GubbinsHost::keep_screen_known() {
	engine_caps();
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
	if (host.is_valid()) {
		for (const char *hook : { "_colour", "_suite_theme", "_show_tooltip", "_hide_tooltip" }) {
			if (host->has_method(hook)) {
				GubbinsUiTheme::warn_gone(godot::String("GubbinsHost.") + hook);
			}
		}
	}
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
