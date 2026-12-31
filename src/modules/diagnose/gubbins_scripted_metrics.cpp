#include "modules/diagnose/gubbins_scripted_metrics.h"

#include <godot_cpp/core/class_db.hpp>

#include "core/text.h"
#include "core/variant_number.h"

namespace gubbins {

void GubbinsScriptedMetrics::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("set_value", "id", "value"), &GubbinsScriptedMetrics::set_value);
	ClassDB::bind_method(D_METHOD("get_value", "id"), &GubbinsScriptedMetrics::get_value);
	ClassDB::bind_method(D_METHOD("set_values", "values"), &GubbinsScriptedMetrics::set_values);
	ClassDB::bind_method(D_METHOD("get_values"), &GubbinsScriptedMetrics::get_values);
	ClassDB::bind_method(D_METHOD("set_verdict", "verdict"), &GubbinsScriptedMetrics::set_verdict);
	ClassDB::bind_method(D_METHOD("get_verdict"), &GubbinsScriptedMetrics::get_verdict);
	ClassDB::bind_method(D_METHOD("set_places", "places"), &GubbinsScriptedMetrics::set_places);
	ClassDB::bind_method(D_METHOD("get_places"), &GubbinsScriptedMetrics::get_places);
	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::DICTIONARY, "values"), "set_values", "get_values");
	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::STRING, "verdict"), "set_verdict", "get_verdict");
	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::PACKED_STRING_ARRAY, "places"), "set_places", "get_places");
}

void GubbinsScriptedMetrics::set_value(const godot::String &id, double value) {
	values_[id] = value;
}

void GubbinsScriptedMetrics::set_values(const godot::Dictionary &values) {
	values_.clear();
	const godot::Array keys = values.keys();
	for (int64_t index = 0; index < keys.size(); ++index) {
		values_[godot::String(keys[index])] = values[keys[index]];
	}
}

double GubbinsScriptedMetrics::get_value(const godot::String &id) const {
	return number_or_nan(values_.get(id, godot::Variant()));
}

std::optional<std::uint32_t> GubbinsScriptedMetrics::resolve(std::string_view id) {
	const godot::String key = string_of(id);
	if (!values_.has(key)) {
		return std::nullopt;
	}
	for (std::size_t index = 0; index < slots_.size(); ++index) {
		if (slots_[index] == key) {
			return static_cast<std::uint32_t>(index);
		}
	}
	slots_.push_back(key);
	return static_cast<std::uint32_t>(slots_.size() - 1);
}

std::string GubbinsScriptedMetrics::slot_id(std::uint32_t slot) const {
	return utf8_of(slots_[slot]);
}

void GubbinsScriptedMetrics::read(std::span<double> values, std::int64_t /*now_usec*/) {
	for (std::size_t index = 0; index < slots_.size() && index < values.size(); ++index) {
		values[index] = get_value(slots_[index]);
	}
}

} // namespace gubbins
