#include "core/gubbins_host.h"

#include <cstddef>
#include <limits>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/translation_server.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/changed_signal.h"
#include "core/headset_link.h"
#include "core/load_resource.h"
#include "core/logic/frame_budget.h"
#include "core/logic/frame_cap.h"
#include "core/text.h"

namespace gubbins {

namespace {

/// The headset's refresh interval in milliseconds, or 0 while no session runs.
double headset_interval_ms() {
	const HeadsetLink *headset = headset_link();
	return headset != nullptr ? headset->interval_ms() : 0.0;
}

} // namespace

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

	ClassDB::bind_method(D_METHOD("colour", "role"), &GubbinsHost::colour);
	ClassDB::bind_method(D_METHOD("show_tooltip", "text", "rect"), &GubbinsHost::show_tooltip);
	ClassDB::bind_method(D_METHOD("hide_tooltip"), &GubbinsHost::hide_tooltip);
	ClassDB::bind_method(D_METHOD("translate", "key"), &GubbinsHost::translate);
	ClassDB::bind_method(D_METHOD("budget", "figure", "tier"), &GubbinsHost::budget);
	ClassDB::bind_method(D_METHOD("tier_name"), &GubbinsHost::tier_name);
	ClassDB::bind_method(D_METHOD("memory_pressure"), &GubbinsHost::memory_pressure);
	ClassDB::bind_method(D_METHOD("frame_cap_ms"), &GubbinsHost::frame_cap_ms);
	ClassDB::bind_method(D_METHOD("frame_cap_name"), &GubbinsHost::frame_cap_name);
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

double GubbinsHost::budget(const godot::StringName &figure, const godot::StringName &tier) const {
	double result = 0.0;
	if (GDVIRTUAL_CALL(_budget, figure, tier, result)) {
		return result;
	}
	const godot::Ref<GubbinsBudget> budgets = get_budgets();
	const auto limit_of = [&](const godot::StringName &name) {
		return budgets.is_valid() ? budgets->get_budget(name, tier) : std::numeric_limits<double>::quiet_NaN();
	};
	const double limit = limit_of(figure);
	// While a headset's session runs, its refresh is the frame's budget, and the frame's parts follow it.
	const double interval_ms = headset_interval_ms();
	return interval_ms > 0.0 ? logic::headset_budget(utf8_of(godot::String(figure)), limit, limit_of("frame_ms"), interval_ms) :
							   limit;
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
	result["system_shortfall"] = 0;
	result["video_shortfall"] = 0;
	return result;
}

namespace {

/// The engine's own caps. The screen is asked for nothing while a headset shows the game.
logic::FrameCaps engine_caps() {
	logic::FrameCaps caps;
	const int32_t max_fps = godot::Engine::get_singleton()->get_max_fps();
	caps.fps_cap_ms = max_fps > 0 ? 1000.0 / static_cast<double>(max_fps) : 0.0;
	caps.headset_ms = headset_interval_ms();
	godot::DisplayServer *display = godot::DisplayServer::get_singleton();
	if (caps.headset_ms <= 0.0 && display->window_get_vsync_mode() != godot::DisplayServer::VSYNC_DISABLED) {
		const double refresh_hz = display->screen_get_refresh_rate();
		caps.screen_ms = refresh_hz > 0.0 ? 1000.0 / refresh_hz : 0.0;
	}
	return caps;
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
