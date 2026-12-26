#include "modules/counters/gubbins_counters.h"

#include <array>
#include <cinttypes>
#include <cstdio>
#include <limits>
#include <optional>

#include <godot_cpp/core/class_db.hpp>

#include "core/gubbins_host.h"
#include "core/gubbins_modules.h"
#include "core/text.h"
#include "modules/counters/counter_figures.h"
#include "modules/counters/counter_reader.h"
#include "modules/counters/counters_settings.h"
#include "modules/counters/logic/counter_reading.h"
#include "modules/counters/platform/counters_platform.h"

namespace gubbins {

namespace {

using counters::CounterId;
using counters::CounterReader;
using counters::CounterReason;

static_assert(static_cast<int>(CounterReason::AVAILABLE) == GubbinsCounters::REASON_AVAILABLE);
static_assert(static_cast<int>(CounterReason::NOT_READ_YET) == GubbinsCounters::REASON_NOT_READ_YET);
static_assert(static_cast<int>(CounterReason::PLATFORM_UNSUPPORTED) == GubbinsCounters::REASON_PLATFORM_UNSUPPORTED);
static_assert(static_cast<int>(CounterReason::MODULE_OFF) == GubbinsCounters::REASON_MODULE_OFF);
static_assert(static_cast<int>(CounterReason::LIBRARY_MISSING) == GubbinsCounters::REASON_LIBRARY_MISSING);
static_assert(static_cast<int>(CounterReason::INTERFACE_MISSING) == GubbinsCounters::REASON_INTERFACE_MISSING);
static_assert(static_cast<int>(CounterReason::COUNTER_MISSING) == GubbinsCounters::REASON_COUNTER_MISSING);
static_assert(static_cast<int>(CounterReason::CALL_FAILED) == GubbinsCounters::REASON_CALL_FAILED);
static_assert(static_cast<int>(CounterReason::NO_ADAPTER_MATCH) == GubbinsCounters::REASON_NO_ADAPTER_MATCH);
static_assert(static_cast<int>(CounterReason::NO_RENDERING_ADAPTER) == GubbinsCounters::REASON_NO_RENDERING_ADAPTER);
static_assert(static_cast<int>(CounterReason::DRIVER_GIVES_NONE) == GubbinsCounters::REASON_DRIVER_GIVES_NONE);
static_assert(static_cast<int>(CounterReason::NO_DRM_DEVICE) == GubbinsCounters::REASON_NO_DRM_DEVICE);
static_assert(static_cast<int>(CounterReason::FILE_UNREADABLE) == GubbinsCounters::REASON_FILE_UNREADABLE);
static_assert(static_cast<int>(CounterReason::PARSE_FAILED) == GubbinsCounters::REASON_PARSE_FAILED);
static_assert(static_cast<int>(CounterReason::NOT_ON_PLATFORM) == GubbinsCounters::REASON_NOT_ON_PLATFORM);
static_assert(static_cast<int>(counters::REASON_COUNT) == GubbinsCounters::REASON_NOT_ON_PLATFORM + 1);

bool running() {
	return GubbinsModules::is_active(COUNTERS_MODULE);
}

/// The counter `id` names now: its value, or why it has none (the module off, where it does not run); nothing for an
/// id that is not a counter's.
std::optional<counters::CounterValue> counter_now(const godot::String &id) {
	const std::optional<CounterId> counter = counters::counter_of(utf8_of(id));
	if (!counter.has_value()) {
		return std::nullopt;
	}
	if (!running()) {
		counters::CounterValue off;
		off.reason = CounterReason::MODULE_OFF;
		return off;
	}
	CounterReader &reader = CounterReader::shared();
	reader.claim();
	return reader.reading()[*counter];
}

/// The text of `reason` with the platform's `status`, in the player's language.
godot::String reason_text(CounterReason reason, std::int64_t status) {
	const std::string_view key = counters::reason_key(reason);
	if (key.empty()) {
		return godot::String();
	}
	// The status as Windows writes one (an HRESULT, a PDH status) and as any other platform's reads plainly.
	std::array<char, 24> code{};
	std::snprintf(code.data(), code.size(), "0x%08" PRIX32, static_cast<std::uint32_t>(status));
	return GubbinsHost::get_installed()->translate_filled(string_of(key), { { "status", godot::String(code.data()) } });
}

} // namespace

void GubbinsCounters::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_static_method("GubbinsCounters", D_METHOD("get_ids"), &GubbinsCounters::get_ids);
	ClassDB::bind_static_method("GubbinsCounters", D_METHOD("is_available", "id"), &GubbinsCounters::is_available);
	ClassDB::bind_static_method("GubbinsCounters", D_METHOD("get_value", "id"), &GubbinsCounters::get_value);
	ClassDB::bind_static_method("GubbinsCounters", D_METHOD("get_reason_code", "id"),
			&GubbinsCounters::get_reason_code);
	ClassDB::bind_static_method("GubbinsCounters", D_METHOD("get_reason", "id"), &GubbinsCounters::get_reason);
	ClassDB::bind_static_method("GubbinsCounters", D_METHOD("private_bytes_now"), &GubbinsCounters::private_bytes_now);
	ClassDB::bind_static_method("GubbinsCounters", D_METHOD("heap_bytes_now"), &GubbinsCounters::heap_bytes_now);
	ClassDB::bind_static_method("GubbinsCounters", D_METHOD("read_process", "pid"), &GubbinsCounters::read_process);
	ClassDB::bind_static_method("GubbinsCounters", D_METHOD("is_reader_running"), &GubbinsCounters::is_reader_running);
	ClassDB::bind_static_method("GubbinsCounters", D_METHOD("get_read_count"), &GubbinsCounters::get_read_count);
	BIND_ENUM_CONSTANT(REASON_AVAILABLE);
	BIND_ENUM_CONSTANT(REASON_NOT_READ_YET);
	BIND_ENUM_CONSTANT(REASON_PLATFORM_UNSUPPORTED);
	BIND_ENUM_CONSTANT(REASON_MODULE_OFF);
	BIND_ENUM_CONSTANT(REASON_LIBRARY_MISSING);
	BIND_ENUM_CONSTANT(REASON_INTERFACE_MISSING);
	BIND_ENUM_CONSTANT(REASON_COUNTER_MISSING);
	BIND_ENUM_CONSTANT(REASON_CALL_FAILED);
	BIND_ENUM_CONSTANT(REASON_NO_ADAPTER_MATCH);
	BIND_ENUM_CONSTANT(REASON_NO_RENDERING_ADAPTER);
	BIND_ENUM_CONSTANT(REASON_DRIVER_GIVES_NONE);
	BIND_ENUM_CONSTANT(REASON_NO_DRM_DEVICE);
	BIND_ENUM_CONSTANT(REASON_FILE_UNREADABLE);
	BIND_ENUM_CONSTANT(REASON_PARSE_FAILED);
	BIND_ENUM_CONSTANT(REASON_NOT_ON_PLATFORM);
}

godot::PackedStringArray GubbinsCounters::get_ids() {
	godot::PackedStringArray ids;
	counters::append_counter_ids(ids);
	return ids;
}

bool GubbinsCounters::is_available(const godot::String &id) {
	const std::optional<counters::CounterValue> counter = counter_now(id);
	return counter.has_value() && counter->available();
}

double GubbinsCounters::get_value(const godot::String &id) {
	const std::optional<counters::CounterValue> counter = counter_now(id);
	return counter.has_value() && counter->available() ? counter->value : std::numeric_limits<double>::quiet_NaN();
}

int64_t GubbinsCounters::get_reason_code(const godot::String &id) {
	const std::optional<counters::CounterValue> counter = counter_now(id);
	return counter.has_value() ? static_cast<int64_t>(counter->reason) : -1;
}

godot::String GubbinsCounters::get_reason(const godot::String &id) {
	const std::optional<counters::CounterValue> counter = counter_now(id);
	return counter.has_value() ? reason_text(counter->reason, counter->status) : godot::String();
}

int64_t GubbinsCounters::private_bytes_now() {
	return running() ? counters::private_bytes_now() : -1;
}

int64_t GubbinsCounters::heap_bytes_now() {
	return running() ? counters::heap_bytes_now() : -1;
}

godot::Dictionary GubbinsCounters::read_process(int64_t pid) {
	counters::ProcessUse use;
	if (running()) {
		use = counters::read_process(pid);
	} else {
		use.reason = CounterReason::MODULE_OFF;
	}
	const bool read = use.reason == CounterReason::AVAILABLE;
	godot::Dictionary result;
	result["processor_seconds"] = read ? use.processor_seconds : -1.0;
	result["operations"] = read ? use.operations : int64_t{ -1 };
	result["reason"] = reason_text(use.reason, use.status);
	return result;
}

bool GubbinsCounters::is_reader_running() {
	return running() && CounterReader::shared().running();
}

int64_t GubbinsCounters::get_read_count() {
	return running() ? CounterReader::shared().read_count() : 0;
}

} // namespace gubbins
