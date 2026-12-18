#include "modules/diagnose/gubbins_bound_by.h"

#include <cstddef>
#include <span>
#include <vector>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>

#include "core/gubbins_host.h"
#include "modules/diagnose/bound_by_feed.h"

namespace gubbins {

static_assert(static_cast<int>(logic::BoundCause::HOST) == GubbinsBoundBy::CAUSE_HOST);
static_assert(static_cast<int>(logic::BoundCause::WAITING) == GubbinsBoundBy::CAUSE_WAITING);
static_assert(static_cast<int>(logic::BoundCause::CAPPED) == GubbinsBoundBy::CAUSE_CAPPED);

void GubbinsBoundBy::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("set_host_rows", "labels", "parts"), &GubbinsBoundBy::set_host_rows);
	ClassDB::bind_method(D_METHOD("add", "now_usec", "frame_ms", "physics_ms", "process_ms", "draw_ms", "gpu_ms",
								 "host_ms"),
			&GubbinsBoundBy::add, DEFVAL(godot::PackedFloat64Array()));
	ClassDB::bind_method(D_METHOD("is_due", "now_usec"), &GubbinsBoundBy::is_due);
	ClassDB::bind_method(D_METHOD("restart"), &GubbinsBoundBy::restart);
	ClassDB::bind_method(D_METHOD("judge", "target_frame_ms", "cap_ms", "memory_pressure"), &GubbinsBoundBy::judge,
			DEFVAL(godot::Dictionary()));
	ClassDB::bind_method(D_METHOD("describe", "cause", "cap_ms", "cap_name"), &GubbinsBoundBy::describe,
			DEFVAL(0.0), DEFVAL(godot::String()));
	ClassDB::bind_method(D_METHOD("get_host_row"), &GubbinsBoundBy::get_host_row);
	ClassDB::bind_method(D_METHOD("get_sample_count"), &GubbinsBoundBy::get_sample_count);
	ClassDB::bind_method(D_METHOD("get_frame_ms"), &GubbinsBoundBy::get_frame_ms);
	ClassDB::bind_method(D_METHOD("get_physics_ms"), &GubbinsBoundBy::get_physics_ms);
	ClassDB::bind_method(D_METHOD("get_process_ms"), &GubbinsBoundBy::get_process_ms);
	ClassDB::bind_method(D_METHOD("get_draw_ms"), &GubbinsBoundBy::get_draw_ms);
	ClassDB::bind_method(D_METHOD("get_gpu_ms"), &GubbinsBoundBy::get_gpu_ms);
	ClassDB::bind_method(D_METHOD("get_host_ms", "row"), &GubbinsBoundBy::get_host_ms);

	BIND_CONSTANT(WINDOW_USEC);
	BIND_ENUM_CONSTANT(CAUSE_NONE);
	BIND_ENUM_CONSTANT(CAUSE_CAPPED);
	BIND_ENUM_CONSTANT(CAUSE_GPU);
	BIND_ENUM_CONSTANT(CAUSE_MEMORY);
	BIND_ENUM_CONSTANT(CAUSE_VIDEO_MEMORY);
	BIND_ENUM_CONSTANT(CAUSE_PHYSICS);
	BIND_ENUM_CONSTANT(CAUSE_PROCESS);
	BIND_ENUM_CONSTANT(CAUSE_DRAW);
	BIND_ENUM_CONSTANT(CAUSE_WAITING);
	BIND_ENUM_CONSTANT(CAUSE_HOST);
}

void GubbinsBoundBy::set_host_rows(const godot::PackedStringArray &labels, const godot::PackedInt32Array &parts) {
	ERR_FAIL_COND_MSG(labels.size() != parts.size(), "GubbinsBoundBy.set_host_rows: a label and a part a row.");
	std::vector<logic::FramePart> declared;
	declared.reserve(static_cast<std::size_t>(parts.size()));
	for (int64_t index = 0; index < parts.size(); ++index) {
		const int32_t part = parts[index];
		ERR_FAIL_COND_MSG(part < GubbinsRowSpec::FRAME_PART_NONE || part > GubbinsRowSpec::FRAME_PART_DRAW,
				"GubbinsBoundBy.set_host_rows: a part is a GubbinsRowSpec.FramePart.");
		declared.push_back(static_cast<logic::FramePart>(part));
	}
	labels_ = labels;
	bound_.set_host_parts(declared);
}

void GubbinsBoundBy::add(int64_t now_usec, double frame_ms, double physics_ms, double process_ms, double draw_ms,
		double gpu_ms, const godot::PackedFloat64Array &host_ms) {
	host_ms_ = host_ms;
	bound_.add(now_usec, frame_ms, physics_ms, process_ms, draw_ms, gpu_ms,
			std::span<const double>(host_ms_.ptr(), static_cast<std::size_t>(host_ms_.size())));
}

GubbinsBoundBy::Cause GubbinsBoundBy::judge(double target_frame_ms, double cap_ms,
		const godot::Dictionary &memory_pressure) {
	pressure_ = memory_pressure;
	logic::BoundByLimits limits;
	limits.target_frame_ms = target_frame_ms;
	limits.cap_ms = cap_ms;
	read_memory_pressure(memory_pressure, limits);
	return static_cast<Cause>(bound_.judge(limits));
}

godot::String GubbinsBoundBy::describe(Cause cause, double cap_ms, const godot::String &cap_name) const {
	const int64_t row = get_host_row();
	return describe_bound_by(bound_, static_cast<logic::BoundCause>(cause), cap_ms, cap_name, pressure_,
			row >= 0 && row < labels_.size() ? labels_[row] : godot::String(), *GubbinsHost::get_installed().ptr());
}

int64_t GubbinsBoundBy::get_host_row() const {
	const std::size_t row = bound_.host_row();
	return row == logic::BoundBy::NO_HOST_ROW ? -1 : static_cast<int64_t>(row);
}

double GubbinsBoundBy::get_host_ms(int64_t row) const {
	return row >= 0 ? bound_.host_ms(static_cast<std::size_t>(row)) : 0.0;
}

} // namespace gubbins
