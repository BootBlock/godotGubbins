#include "core/gubbins_host.h"

#include <cmath>
#include <limits>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/translation_server.hpp>
#include <godot_cpp/core/class_db.hpp>

#include "core/default_palette.h"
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

	ClassDB::bind_method(D_METHOD("colour", "role"), &GubbinsHost::colour);
	ClassDB::bind_method(D_METHOD("show_tooltip", "text", "rect"), &GubbinsHost::show_tooltip);
	ClassDB::bind_method(D_METHOD("hide_tooltip"), &GubbinsHost::hide_tooltip);
	ClassDB::bind_method(D_METHOD("translate", "key"), &GubbinsHost::translate);
	ClassDB::bind_method(D_METHOD("budget", "figure", "tier"), &GubbinsHost::budget);
	ClassDB::bind_method(D_METHOD("tier_name"), &GubbinsHost::tier_name);
	ClassDB::bind_method(D_METHOD("memory_pressure"), &GubbinsHost::memory_pressure);
	ClassDB::bind_method(D_METHOD("frame_cap_ms"), &GubbinsHost::frame_cap_ms);
	ClassDB::bind_static_method("GubbinsHost", D_METHOD("install", "host"), &GubbinsHost::install);
	ClassDB::bind_static_method("GubbinsHost", D_METHOD("get_installed"), &GubbinsHost::get_installed);
}

godot::Color GubbinsHost::colour(const godot::StringName &role) const {
	godot::Color result;
	if (GDVIRTUAL_CALL(_colour, role, result)) {
		return result;
	}
	const PaletteEntry &entry = default_colour_of(utf8_of(role));
	return godot::Color(entry.r, entry.g, entry.b, entry.a);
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

double GubbinsHost::budget(const godot::StringName &figure, const godot::StringName &tier) const {
	double result = 0.0;
	if (GDVIRTUAL_CALL(_budget, figure, tier, result)) {
		return result;
	}
	return std::numeric_limits<double>::quiet_NaN();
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

double GubbinsHost::frame_cap_ms() const {
	double result = 0.0;
	if (GDVIRTUAL_CALL(_frame_cap_ms, result)) {
		return result;
	}
	const int32_t max_fps = godot::Engine::get_singleton()->get_max_fps();
	double cap_ms = max_fps > 0 ? 1000.0 / static_cast<double>(max_fps) : 0.0;
	godot::DisplayServer *display = godot::DisplayServer::get_singleton();
	if (display->window_get_vsync_mode() != godot::DisplayServer::VSYNC_DISABLED) {
		const double refresh_hz = display->screen_get_refresh_rate();
		if (refresh_hz > 0.0) {
			cap_ms = std::fmax(cap_ms, 1000.0 / refresh_hz);
		}
	}
	return cap_ms;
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
