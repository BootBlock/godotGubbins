#include "core/gubbins_run_stats.h"

#include <cstring>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace gubbins {

void GubbinsRunStats::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("reserve", "frames"), &GubbinsRunStats::reserve);
	ClassDB::bind_method(D_METHOD("add", "ms"), &GubbinsRunStats::add);
	ClassDB::bind_method(D_METHOD("clear"), &GubbinsRunStats::clear);
	ClassDB::bind_method(D_METHOD("count"), &GubbinsRunStats::count);
	ClassDB::bind_method(D_METHOD("total"), &GubbinsRunStats::total);
	ClassDB::bind_method(D_METHOD("mean"), &GubbinsRunStats::mean);
	ClassDB::bind_method(D_METHOD("percentile", "share"), &GubbinsRunStats::percentile);
	ClassDB::bind_method(D_METHOD("median"), &GubbinsRunStats::median);
	ClassDB::bind_method(D_METHOD("worst"), &GubbinsRunStats::worst);
	ClassDB::bind_method(D_METHOD("best"), &GubbinsRunStats::best);
	ClassDB::bind_method(D_METHOD("describe"), &GubbinsRunStats::describe);
	ClassDB::bind_method(D_METHOD("get_times"), &GubbinsRunStats::get_times);
	ClassDB::bind_static_method("GubbinsRunStats", D_METHOD("percentile_of", "ordered", "share"),
			&GubbinsRunStats::percentile_of);
}

void GubbinsRunStats::reserve(int64_t frames) {
	ERR_FAIL_COND_MSG(frames < 0, "GubbinsRunStats.reserve: the frame count is negative.");
	run_.reserve(static_cast<std::size_t>(frames));
}

void GubbinsRunStats::add(double ms) {
	ERR_FAIL_COND_MSG(!run_.add(static_cast<float>(ms)), "GubbinsRunStats.add: a frame time that is not a number.");
}

void GubbinsRunStats::clear() {
	run_.clear();
}

int64_t GubbinsRunStats::count() const {
	return static_cast<int64_t>(run_.count());
}

double GubbinsRunStats::total() const {
	return run_.total();
}

double GubbinsRunStats::mean() const {
	return run_.mean();
}

double GubbinsRunStats::percentile(double share) const {
	return run_.percentile(share);
}

double GubbinsRunStats::median() const {
	return run_.percentile(0.5);
}

double GubbinsRunStats::worst() const {
	return run_.worst();
}

double GubbinsRunStats::best() const {
	return run_.best();
}

godot::String GubbinsRunStats::describe() const {
	return godot::vformat("%d frames, mean %.2f ms, median %.2f, 99th %.2f, worst %.2f", count(), mean(), median(),
			percentile(0.99), worst());
}

godot::PackedFloat32Array GubbinsRunStats::get_times() const {
	godot::PackedFloat32Array times;
	const std::vector<float> &held = run_.times();
	times.resize(static_cast<int64_t>(held.size()));
	if (!held.empty()) {
		std::memcpy(times.ptrw(), held.data(), held.size() * sizeof(float));
	}
	return times;
}

double GubbinsRunStats::percentile_of(const godot::PackedFloat32Array &ordered, double share) {
	return logic::RunStats::percentile_of(ordered.ptr(), static_cast<std::size_t>(ordered.size()), share);
}

} // namespace gubbins
