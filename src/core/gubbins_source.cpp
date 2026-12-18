#include "core/gubbins_source.h"

#include <cmath>
#include <limits>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>

namespace gubbins {

void GubbinsRowSpec::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("set_id", "id"), &GubbinsRowSpec::set_id);
	ClassDB::bind_method(D_METHOD("get_id"), &GubbinsRowSpec::get_id);
	ClassDB::bind_method(D_METHOD("set_label_key", "key"), &GubbinsRowSpec::set_label_key);
	ClassDB::bind_method(D_METHOD("get_label_key"), &GubbinsRowSpec::get_label_key);
	ClassDB::bind_method(D_METHOD("set_tooltip_key", "key"), &GubbinsRowSpec::set_tooltip_key);
	ClassDB::bind_method(D_METHOD("get_tooltip_key"), &GubbinsRowSpec::get_tooltip_key);
	ClassDB::bind_method(D_METHOD("set_unit", "unit"), &GubbinsRowSpec::set_unit);
	ClassDB::bind_method(D_METHOD("get_unit"), &GubbinsRowSpec::get_unit);
	ClassDB::bind_method(D_METHOD("set_precision", "digits"), &GubbinsRowSpec::set_precision);
	ClassDB::bind_method(D_METHOD("get_precision"), &GubbinsRowSpec::get_precision);
	ClassDB::bind_method(D_METHOD("set_budget_figure", "figure"), &GubbinsRowSpec::set_budget_figure);
	ClassDB::bind_method(D_METHOD("get_budget_figure"), &GubbinsRowSpec::get_budget_figure);
	ClassDB::bind_method(D_METHOD("set_frame_part", "part"), &GubbinsRowSpec::set_frame_part);
	ClassDB::bind_method(D_METHOD("get_frame_part"), &GubbinsRowSpec::get_frame_part);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "id"), "set_id", "get_id");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "label_key"), "set_label_key", "get_label_key");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "tooltip_key"), "set_tooltip_key", "get_tooltip_key");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "unit", godot::PROPERTY_HINT_ENUM,
						 "None,Milliseconds,Count,Bytes,Percent,Frames per second"),
			"set_unit", "get_unit");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "precision", godot::PROPERTY_HINT_RANGE, "0,6"), "set_precision",
			"get_precision");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "budget_figure"), "set_budget_figure", "get_budget_figure");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "frame_part", godot::PROPERTY_HINT_ENUM, "None,Physics,Process,Draw"),
			"set_frame_part", "get_frame_part");

	BIND_ENUM_CONSTANT(UNIT_NONE);
	BIND_ENUM_CONSTANT(UNIT_MILLISECONDS);
	BIND_ENUM_CONSTANT(UNIT_COUNT);
	BIND_ENUM_CONSTANT(UNIT_BYTES);
	BIND_ENUM_CONSTANT(UNIT_PERCENT);
	BIND_ENUM_CONSTANT(UNIT_FRAMES_PER_SECOND);
	BIND_ENUM_CONSTANT(FRAME_PART_NONE);
	BIND_ENUM_CONSTANT(FRAME_PART_PHYSICS);
	BIND_ENUM_CONSTANT(FRAME_PART_PROCESS);
	BIND_ENUM_CONSTANT(FRAME_PART_DRAW);
}

void GubbinsSource::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	GDVIRTUAL_BIND(_get_rows);
	GDVIRTUAL_BIND(_get_rate_hz);
	GDVIRTUAL_BIND(_sample, "now_usec");
	GDVIRTUAL_BIND(_shown);
	GDVIRTUAL_BIND(_hidden);

	ClassDB::bind_method(D_METHOD("get_rows"), &GubbinsSource::get_rows);
	ClassDB::bind_method(D_METHOD("get_rate_hz"), &GubbinsSource::get_rate_hz);
	ClassDB::bind_method(D_METHOD("acquire_shown"), &GubbinsSource::acquire_shown);
	ClassDB::bind_method(D_METHOD("release_shown"), &GubbinsSource::release_shown);
	ClassDB::bind_method(D_METHOD("is_shown"), &GubbinsSource::is_shown);
	ClassDB::bind_method(D_METHOD("poll", "now_usec"), &GubbinsSource::poll);
	ClassDB::bind_method(D_METHOD("get_values"), &GubbinsSource::get_values);
	ClassDB::bind_method(D_METHOD("get_sample_count"), &GubbinsSource::get_sample_count);
}

void GubbinsSource::declare() {
	if (declared_) {
		return;
	}
	declared_ = true;
	GDVIRTUAL_CALL(_get_rows, rows_);
	double rate = DEFAULT_RATE_HZ;
	if (GDVIRTUAL_CALL(_get_rate_hz, rate) && !(rate > 0.0 && std::isfinite(rate))) {
		ERR_PRINT("GubbinsSource: _get_rate_hz must answer a rate above 0; the default rate is used.");
		rate = DEFAULT_RATE_HZ;
	}
	rate_hz_ = rate;
	clock_.set_interval(static_cast<int64_t>(std::llround(1'000'000.0 / rate_hz_)));
	values_.resize(rows_.size());
	values_.fill(std::numeric_limits<double>::quiet_NaN());
}

godot::TypedArray<GubbinsRowSpec> GubbinsSource::get_rows() {
	declare();
	return rows_;
}

double GubbinsSource::get_rate_hz() {
	declare();
	return rate_hz_;
}

int64_t GubbinsSource::get_interval_usec() {
	declare();
	return clock_.interval();
}

void GubbinsSource::acquire_shown() {
	if (shown_holders_.acquire() == logic::ProbeChange::TURNED_ON) {
		declare();
		clock_.reset();
		GDVIRTUAL_CALL(_shown);
	}
}

void GubbinsSource::release_shown() {
	const logic::ProbeChange change = shown_holders_.release();
	ERR_FAIL_COND_MSG(change == logic::ProbeChange::UNBALANCED,
			"GubbinsSource: release_shown was called more often than acquire_shown.");
	if (change == logic::ProbeChange::TURNED_OFF) {
		GDVIRTUAL_CALL(_hidden);
	}
}

bool GubbinsSource::poll(int64_t now_usec) {
	if (!is_shown() || !clock_.due(now_usec)) {
		return false;
	}
	godot::PackedFloat64Array sampled;
	if (!GDVIRTUAL_CALL(_sample, now_usec, sampled)) {
		return false;
	}
	ERR_FAIL_COND_V_MSG(sampled.size() != values_.size(), false,
			godot::vformat("GubbinsSource: _sample answered %d values for %d rows.", sampled.size(), values_.size()));
	values_ = sampled;
	++sample_count_;
	return true;
}

} // namespace gubbins
