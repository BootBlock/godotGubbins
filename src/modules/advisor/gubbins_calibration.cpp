#include "modules/advisor/gubbins_calibration.h"

#include <optional>
#include <string>
#include <utility>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/load_resource.h"
#include "core/text.h"
#include "core/variant_number.h"
#include "modules/advisor/advisor_settings.h"

namespace gubbins {

void GubbinsCalibration::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("set_entries", "entries"), &GubbinsCalibration::set_entries);
	ClassDB::bind_method(D_METHOD("get_entries"), &GubbinsCalibration::get_entries);
	ClassDB::bind_method(D_METHOD("get_problems"), &GubbinsCalibration::get_problems);
	ClassDB::bind_static_method("GubbinsCalibration", D_METHOD("shipped"), &GubbinsCalibration::shipped);
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "entries", godot::PROPERTY_HINT_ARRAY_TYPE, "Dictionary"), "set_entries",
			"get_entries");
}

void GubbinsCalibration::set_entries(const godot::TypedArray<godot::Dictionary> &entries) {
	entries_ = entries;
	parsed_.clear();
	problems_.clear();
	for (int64_t index = 0; index < entries_.size(); ++index) {
		const godot::Dictionary given = entries_[index];
		const auto text = [&given](const char *key) {
			return utf8_of(godot::String(given.get(key, godot::String())));
		};
		advisor::CalibrationEntry entry;
		entry.shape = text("shape");
		entry.platform = text("platform");
		entry.engine = text("engine");
		entry.measured_on = text("measured_on");
		entry.method = text("method");
		entry.low = number_or_nan(given.get("low", godot::Variant()));
		entry.high = number_or_nan(given.get("high", godot::Variant()));
		const std::string target = text("target");
		const std::optional<advisor::Target> named = advisor::target_named(target);
		entry.target = named.value_or(advisor::Target::DO_LESS_WORK);
		const std::optional<std::string> problem = named.has_value() ?
				advisor::calibration_problem(entry) :
				std::optional<std::string>("'" + target + "' is not a target");
		if (problem.has_value()) {
			problems_.push_back("entry " + godot::String::num_int64(index + 1) + ": " + string_of(*problem));
			continue;
		}
		parsed_.push_back(std::move(entry));
	}
	emit_changed();
}

godot::Ref<GubbinsCalibration> GubbinsCalibration::shipped() {
	return load_if_exists<GubbinsCalibration>(SHIPPED_CALIBRATION);
}

} // namespace gubbins
