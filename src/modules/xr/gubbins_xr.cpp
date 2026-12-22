#include "modules/xr/gubbins_xr.h"

#include <optional>

#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>

#include "core/gubbins_host.h"
#include "core/text.h"
#include "modules/xr/gubbins_xr_frame_wrapper.h"
#include "modules/xr/xr_figures.h"
#include "modules/xr/xr_session.h"

namespace gubbins {

namespace {

static_assert(static_cast<int>(xr::Reason::AVAILABLE) == GubbinsXR::REASON_AVAILABLE);
static_assert(static_cast<int>(xr::Reason::MODULE_OFF) == GubbinsXR::REASON_MODULE_OFF);
static_assert(static_cast<int>(xr::Reason::MEASURE_OFF) == GubbinsXR::REASON_MEASURE_OFF);
static_assert(static_cast<int>(xr::Reason::IN_EDITOR) == GubbinsXR::REASON_IN_EDITOR);
static_assert(static_cast<int>(xr::Reason::OPENXR_OFF) == GubbinsXR::REASON_OPENXR_OFF);
static_assert(static_cast<int>(xr::Reason::NO_SESSION) == GubbinsXR::REASON_NO_SESSION);
static_assert(static_cast<int>(xr::Reason::NOT_FOCUSED) == GubbinsXR::REASON_NOT_FOCUSED);
static_assert(static_cast<int>(xr::Reason::NOT_READ_YET) == GubbinsXR::REASON_NOT_READ_YET);
static_assert(static_cast<int>(xr::Reason::NO_REFRESH_RATE) == GubbinsXR::REASON_NO_REFRESH_RATE);
static_assert(static_cast<int>(xr::Reason::NO_CLOCK) == GubbinsXR::REASON_NO_CLOCK);
static_assert(static_cast<int>(xr::Reason::NOTHING_SUBMITTED) == GubbinsXR::REASON_NOTHING_SUBMITTED);
static_assert(static_cast<int>(xr::REASON_COUNT) == GubbinsXR::REASON_NOTHING_SUBMITTED + 1);

static_assert(static_cast<int>(xr::Foveation::NOT_ASKED) == GubbinsXR::FOVEATION_NOT_ASKED);
static_assert(static_cast<int>(xr::Foveation::APPLIED) == GubbinsXR::FOVEATION_APPLIED);
static_assert(static_cast<int>(xr::Foveation::ENGINE_PATTERN) == GubbinsXR::FOVEATION_ENGINE_PATTERN);
static_assert(static_cast<int>(xr::Foveation::VIEWPORT_OFF) == GubbinsXR::FOVEATION_VIEWPORT_OFF);
static_assert(static_cast<int>(xr::Foveation::RUNTIME_WITHOUT) == GubbinsXR::FOVEATION_RUNTIME_WITHOUT);
static_assert(static_cast<int>(xr::Foveation::FORWARD_PLUS) == GubbinsXR::FOVEATION_FORWARD_PLUS);

/// The figure `id` names now, or nothing for an id that is not a headset's.
std::optional<xr::Reading> reading_now(const godot::String &id) {
	const std::optional<xr::FigureId> figure = xr::figure_of(utf8_of(id));
	if (!figure.has_value()) {
		return std::nullopt;
	}
	xr::Headset &headset = GubbinsXRFrameWrapper::headset();
	const auto now = static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec());
	return headset.read(*figure, headset.held() ? headset.summarise(now) : xr::FrameSummary());
}

} // namespace

void GubbinsXR::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_static_method("GubbinsXR", D_METHOD("get_ids"), &GubbinsXR::get_ids);
	ClassDB::bind_static_method("GubbinsXR", D_METHOD("is_available", "id"), &GubbinsXR::is_available);
	ClassDB::bind_static_method("GubbinsXR", D_METHOD("get_value", "id"), &GubbinsXR::get_value);
	ClassDB::bind_static_method("GubbinsXR", D_METHOD("get_reason_code", "id"), &GubbinsXR::get_reason_code);
	ClassDB::bind_static_method("GubbinsXR", D_METHOD("get_reason", "id"), &GubbinsXR::get_reason);
	ClassDB::bind_static_method("GubbinsXR", D_METHOD("is_measuring"), &GubbinsXR::is_measuring);
	ClassDB::bind_static_method("GubbinsXR", D_METHOD("is_recording"), &GubbinsXR::is_recording);
	ClassDB::bind_static_method("GubbinsXR", D_METHOD("get_session"), &GubbinsXR::get_session);
	ClassDB::bind_static_method("GubbinsXR", D_METHOD("get_foveation"), &GubbinsXR::get_foveation);
	ClassDB::bind_static_method("GubbinsXR", D_METHOD("get_foveation_text"), &GubbinsXR::get_foveation_text);
	BIND_ENUM_CONSTANT(REASON_AVAILABLE);
	BIND_ENUM_CONSTANT(REASON_MODULE_OFF);
	BIND_ENUM_CONSTANT(REASON_MEASURE_OFF);
	BIND_ENUM_CONSTANT(REASON_IN_EDITOR);
	BIND_ENUM_CONSTANT(REASON_OPENXR_OFF);
	BIND_ENUM_CONSTANT(REASON_NO_SESSION);
	BIND_ENUM_CONSTANT(REASON_NOT_FOCUSED);
	BIND_ENUM_CONSTANT(REASON_NOT_READ_YET);
	BIND_ENUM_CONSTANT(REASON_NO_REFRESH_RATE);
	BIND_ENUM_CONSTANT(REASON_NO_CLOCK);
	BIND_ENUM_CONSTANT(REASON_NOTHING_SUBMITTED);
	BIND_ENUM_CONSTANT(FOVEATION_UNKNOWN);
	BIND_ENUM_CONSTANT(FOVEATION_NOT_ASKED);
	BIND_ENUM_CONSTANT(FOVEATION_APPLIED);
	BIND_ENUM_CONSTANT(FOVEATION_ENGINE_PATTERN);
	BIND_ENUM_CONSTANT(FOVEATION_VIEWPORT_OFF);
	BIND_ENUM_CONSTANT(FOVEATION_RUNTIME_WITHOUT);
	BIND_ENUM_CONSTANT(FOVEATION_FORWARD_PLUS);
}

godot::PackedStringArray GubbinsXR::get_ids() {
	godot::PackedStringArray ids;
	xr::append_figure_ids(ids);
	return ids;
}

bool GubbinsXR::is_available(const godot::String &id) {
	const std::optional<xr::Reading> reading = reading_now(id);
	return reading.has_value() && reading->available();
}

double GubbinsXR::get_value(const godot::String &id) {
	return reading_now(id).value_or(xr::Reading()).value;
}

int64_t GubbinsXR::get_reason_code(const godot::String &id) {
	const std::optional<xr::Reading> reading = reading_now(id);
	return reading.has_value() ? static_cast<int64_t>(reading->reason) : -1;
}

godot::String GubbinsXR::get_reason(const godot::String &id) {
	const std::optional<xr::Reading> reading = reading_now(id);
	if (!reading.has_value() || reading->available()) {
		return godot::String();
	}
	return GubbinsHost::get_installed()->translate(string_of(xr::reason_key(reading->reason)));
}

bool GubbinsXR::is_measuring() {
	return GubbinsXRFrameWrapper::headset().load() == xr::LoadState::MEASURES;
}

bool GubbinsXR::is_recording() {
	return GubbinsXRFrameWrapper::headset().held();
}

godot::Dictionary GubbinsXR::get_session() {
	return xr::session_header();
}

GubbinsXR::Foveation GubbinsXR::get_foveation() {
	const std::optional<xr::Foveation> foveation = xr::foveation_now();
	return foveation.has_value() ? static_cast<Foveation>(*foveation) : FOVEATION_UNKNOWN;
}

godot::String GubbinsXR::get_foveation_text() {
	const std::optional<xr::Foveation> foveation = xr::foveation_now();
	return foveation.has_value() ? GubbinsHost::get_installed()->translate(xr::foveation_key(*foveation)) :
								   godot::String();
}

} // namespace gubbins
