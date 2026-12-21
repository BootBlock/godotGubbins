#include "modules/advisor/gubbins_static_read.h"

#include <algorithm>
#include <cstddef>
#include <limits>

#include <godot_cpp/core/class_db.hpp>

#include "core/text.h"

namespace gubbins {

namespace {

std::uint32_t line_of(int64_t line) {
	return static_cast<std::uint32_t>(
			std::clamp<int64_t>(line, 0, static_cast<int64_t>(std::numeric_limits<std::uint32_t>::max())));
}

void put_lines(godot::Dictionary &described, const advisor::LineRange &lines) {
	described["first_line"] = static_cast<int64_t>(lines.first);
	described["last_line"] = static_cast<int64_t>(lines.last);
}

/// The name of the function at `index` of `read`, or empty for none.
godot::String function_name(const advisor::StaticRead &read, std::uint32_t index) {
	return index < read.functions().size() ? string_of(read.functions()[index].name) : godot::String();
}

} // namespace

void GubbinsStaticRead::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_static_method("GubbinsStaticRead", D_METHOD("read", "script"), &GubbinsStaticRead::read);
	ClassDB::bind_static_method("GubbinsStaticRead", D_METHOD("read_text", "source"), &GubbinsStaticRead::read_text);
	ClassDB::bind_method(D_METHOD("get_reason"), &GubbinsStaticRead::get_reason);
	ClassDB::bind_method(D_METHOD("is_complete"), &GubbinsStaticRead::is_complete);
	ClassDB::bind_method(D_METHOD("get_functions"), &GubbinsStaticRead::get_functions);
	ClassDB::bind_method(D_METHOD("get_loops"), &GubbinsStaticRead::get_loops);
	ClassDB::bind_method(D_METHOD("get_scopes"), &GubbinsStaticRead::get_scopes);
	ClassDB::bind_method(D_METHOD("get_marks", "first_line", "last_line"), &GubbinsStaticRead::get_marks);
	BIND_ENUM_CONSTANT(REASON_NONE);
	BIND_ENUM_CONSTANT(REASON_SOURCE_UNAVAILABLE);
	BIND_ENUM_CONSTANT(REASON_NOT_GDSCRIPT);
}

godot::Ref<GubbinsStaticRead> GubbinsStaticRead::read(const godot::Ref<godot::Script> &script) {
	godot::Ref<GubbinsStaticRead> made;
	made.instantiate();
	if (script.is_null() || !script->is_class("GDScript")) {
		return made;
	}
	const godot::String source = script->get_source_code();
	if (source.is_empty()) {
		made->reason_ = REASON_SOURCE_UNAVAILABLE;
		return made;
	}
	return read_text(source);
}

godot::Ref<GubbinsStaticRead> GubbinsStaticRead::read_text(const godot::String &source) {
	godot::Ref<GubbinsStaticRead> made;
	made.instantiate();
	made->reason_ = REASON_NONE;
	made->read_ = std::make_shared<const advisor::StaticRead>(advisor::StaticRead::of(utf8_of(source)));
	return made;
}

godot::TypedArray<godot::Dictionary> GubbinsStaticRead::get_functions() const {
	godot::TypedArray<godot::Dictionary> functions;
	if (read_ == nullptr) {
		return functions;
	}
	for (const advisor::ScriptFunction &function : read_->functions()) {
		godot::Dictionary described;
		described["name"] = string_of(function.name);
		described["owner"] = string_of(function.owner);
		put_lines(described, function.lines);
		described["per_frame"] = function.per_frame;
		functions.push_back(described);
	}
	return functions;
}

godot::TypedArray<godot::Dictionary> GubbinsStaticRead::get_loops() const {
	godot::TypedArray<godot::Dictionary> loops;
	if (read_ == nullptr) {
		return loops;
	}
	for (const advisor::ScriptLoop &loop : read_->loops()) {
		godot::Dictionary described;
		described["iterated"] = string_of(loop.iterated);
		put_lines(described, loop.lines);
		described["depth"] = static_cast<int64_t>(loop.depth);
		described["function"] = function_name(*read_, loop.function);
		loops.push_back(described);
	}
	return loops;
}

godot::TypedArray<godot::Dictionary> GubbinsStaticRead::get_scopes() const {
	godot::TypedArray<godot::Dictionary> scopes;
	if (read_ == nullptr) {
		return scopes;
	}
	for (const advisor::ScopeSite &scope : read_->scopes()) {
		godot::Dictionary described;
		described["name"] = string_of(scope.name);
		described["name_text"] = string_of(scope.name_text);
		described["subject"] = string_of(scope.subject);
		put_lines(described, scope.lines);
		described["function"] = function_name(*read_, scope.function);
		described["in_loop"] = scope.in_loop;
		described["closed"] = scope.closed;
		scopes.push_back(described);
	}
	return scopes;
}

godot::Dictionary GubbinsStaticRead::get_marks(int64_t first_line, int64_t last_line) const {
	godot::Dictionary marks;
	if (read_ == nullptr) {
		return marks;
	}
	const advisor::Marks counted = read_->marks(advisor::LineRange{ line_of(first_line), line_of(last_line) });
	for (std::size_t index = 0; index < advisor::MARK_COUNT; ++index) {
		const auto mark = static_cast<advisor::Mark>(index);
		marks[string_of(advisor::mark_name(mark))] = counted[mark];
	}
	return marks;
}

} // namespace gubbins
