#include "modules/capture/gubbins_scope.h"

#include <godot_cpp/core/class_db.hpp>

#include "modules/capture/scope_recorder.h"

namespace gubbins {

namespace capture {
/// The native helper's own resolution of its methods (`scope_helper_check.cpp`, built as another extension builds
/// it).
bool native_helper_bound();
} // namespace capture

void GubbinsScope::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_static_method("GubbinsScope", D_METHOD("begin", "name"), &GubbinsScope::begin);
	ClassDB::bind_static_method("GubbinsScope", D_METHOD("begin_for", "name", "subject"), &GubbinsScope::begin_for);
	ClassDB::bind_static_method("GubbinsScope", D_METHOD("elements", "count"), &GubbinsScope::elements);
	ClassDB::bind_static_method("GubbinsScope", D_METHOD("end"), &GubbinsScope::end);
	ClassDB::bind_static_method("GubbinsScope", D_METHOD("end_with", "result"), &GubbinsScope::end_with);
	ClassDB::bind_static_method("GubbinsScope", D_METHOD("end_with_hash", "result_hash"), &GubbinsScope::end_with_hash);
	ClassDB::bind_static_method("GubbinsScope", D_METHOD("is_recording"), &GubbinsScope::is_recording);
	ClassDB::bind_static_method("GubbinsScope", D_METHOD("get_names"), &GubbinsScope::get_names);
	ClassDB::bind_static_method("GubbinsScope", D_METHOD("get_faults"), &GubbinsScope::get_faults);
	ClassDB::bind_static_method(
			"GubbinsScope", D_METHOD("is_native_helper_bound"), &GubbinsScope::is_native_helper_bound);
}

godot::PackedStringArray GubbinsScope::get_names() {
	const capture::ScopeRecorder *recorder = capture::ScopeRecorder::get();
	return recorder != nullptr ? recorder->names() : godot::PackedStringArray();
}

godot::Dictionary GubbinsScope::get_faults() {
	const capture::ScopeRecorder *recorder = capture::ScopeRecorder::get();
	return recorder != nullptr ? recorder->faults() : godot::Dictionary();
}

bool GubbinsScope::is_native_helper_bound() {
	return capture::native_helper_bound();
}

} // namespace gubbins
