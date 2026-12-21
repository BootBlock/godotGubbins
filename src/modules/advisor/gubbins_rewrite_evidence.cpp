#include "modules/advisor/gubbins_rewrite_evidence.h"

#include <algorithm>
#include <cstdint>

#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/variant.hpp>

#include "core/load_resource.h"

namespace gubbins {

namespace {

/// The most lines of the hot path's source a prompt holds; what is past them is in the project.
constexpr int64_t MAX_SOURCE_LINES = 120;

/// The type a property's description names, as GDScript writes it: `none` where it names none.
godot::String type_of(const godot::Dictionary &described, const char *none) {
	const int64_t type = described.get("type", 0);
	const godot::String class_name = described.get("class_name", godot::String());
	if (type == godot::Variant::OBJECT && !class_name.is_empty()) {
		return class_name;
	}
	if (type != godot::Variant::NIL) {
		return godot::Variant::get_type_name(static_cast<godot::Variant::Type>(type));
	}
	const uint64_t usage = described.get("usage", 0);
	return (usage & godot::PROPERTY_USAGE_NIL_IS_VARIANT) != 0 ? godot::String("Variant") : godot::String(none);
}

/// `name(argument: type, ...)` of a method's or a signal's description.
godot::String signature_of(const godot::Dictionary &described) {
	godot::String signature = godot::String(described.get("name", godot::String())) + godot::String("(");
	const godot::Array arguments = described.get("args", godot::Array());
	for (int64_t index = 0; index < arguments.size(); ++index) {
		const godot::Dictionary argument = arguments[index];
		signature += (index > 0 ? godot::String(", ") : godot::String()) +
				godot::String(argument.get("name", godot::String())) + godot::String(": ") +
				type_of(argument, "Variant");
	}
	return signature + godot::String(")");
}

bool is_public(const godot::Dictionary &described) {
	const godot::String name = described.get("name", godot::String());
	return !name.is_empty() && !name.begins_with("_") && !name.begins_with("@");
}

/// Adds `line` unless it is there: a script's lists name what it overrides once for each class.
void add_once(godot::PackedStringArray &lines, const godot::String &line) {
	if (!lines.has(line)) {
		lines.push_back(line);
	}
}

/// The lines `first` to `last` (from 1) of `source`, at most `MAX_SOURCE_LINES`.
godot::String lines_of(const godot::String &source, int64_t first, int64_t last) {
	const godot::PackedStringArray lines = source.split("\n");
	const int64_t end = std::min({ last, lines.size(), first + MAX_SOURCE_LINES - 1 });
	godot::String taken;
	for (int64_t line = std::max<int64_t>(first, 1); line <= end; ++line) {
		taken += lines[line - 1] + godot::String("\n");
	}
	return taken;
}

} // namespace

void GubbinsRewriteEvidence::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_static_method("GubbinsRewriteEvidence", D_METHOD("gather_rewrite", "finding", "advice"),
			&GubbinsRewriteEvidence::gather_rewrite);
	ClassDB::bind_static_method("GubbinsRewriteEvidence", D_METHOD("api_of", "script"), &GubbinsRewriteEvidence::api_of);
	ClassDB::bind_method(D_METHOD("set_advice", "advice"), &GubbinsRewriteEvidence::set_advice);
	ClassDB::bind_method(D_METHOD("get_advice"), &GubbinsRewriteEvidence::get_advice);
	ClassDB::bind_method(D_METHOD("set_source_lines", "source"), &GubbinsRewriteEvidence::set_source_lines);
	ClassDB::bind_method(D_METHOD("get_source_lines"), &GubbinsRewriteEvidence::get_source_lines);
	ClassDB::bind_method(D_METHOD("set_public_api", "api"), &GubbinsRewriteEvidence::set_public_api);
	ClassDB::bind_method(D_METHOD("get_public_api"), &GubbinsRewriteEvidence::get_public_api);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "advice", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsAdvice",
						 godot::PROPERTY_USAGE_NONE),
			"set_advice", "get_advice");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "source_lines"), "set_source_lines", "get_source_lines");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "public_api"), "set_public_api", "get_public_api");
}

godot::Ref<GubbinsRewriteEvidence> GubbinsRewriteEvidence::gather_rewrite(
		const godot::Ref<GubbinsFinding> &finding, const godot::Ref<GubbinsAdvice> &advice) {
	godot::Ref<GubbinsRewriteEvidence> evidence;
	evidence.instantiate();
	evidence->gather_facts(finding);
	evidence->advice_ = advice;
	if (advice.is_null() || advice->get_script_path().is_empty()) {
		return evidence;
	}
	// The script runs already, so this answers the resource in use, which only the main thread may read.
	const godot::Ref<godot::Script> script = load_if_exists<godot::Script>(advice->get_script_path());
	if (script.is_valid()) {
		evidence->source_lines_ =
				lines_of(script->get_source_code(), advice->get_first_line(), advice->get_last_line());
		evidence->public_api_ = api_of(script);
	}
	return evidence;
}

godot::PackedStringArray GubbinsRewriteEvidence::api_of(const godot::Ref<godot::Script> &script) {
	godot::PackedStringArray api;
	if (script.is_null()) {
		return api;
	}
	const godot::String global_name = script->get_global_name();
	if (!global_name.is_empty()) {
		api.push_back(godot::String("class_name ") + global_name);
	}
	const godot::TypedArray<godot::Dictionary> signals = script->get_script_signal_list();
	for (int64_t index = 0; index < signals.size(); ++index) {
		const godot::Dictionary described = signals[index];
		if (is_public(described)) {
			add_once(api, godot::String("signal ") + signature_of(described));
		}
	}
	const godot::TypedArray<godot::Dictionary> properties = script->get_script_property_list();
	for (int64_t index = 0; index < properties.size(); ++index) {
		const godot::Dictionary described = properties[index];
		const uint64_t usage = described.get("usage", 0);
		// The list also holds the headings of the inspector's groups, which are no variables.
		if ((usage & godot::PROPERTY_USAGE_SCRIPT_VARIABLE) == 0 || !is_public(described)) {
			continue;
		}
		const bool exported = (usage & godot::PROPERTY_USAGE_EDITOR) != 0;
		add_once(api, godot::String(exported ? "@export var " : "var ") +
						godot::String(described.get("name", godot::String())) + godot::String(": ") +
						type_of(described, "Variant"));
	}
	const godot::TypedArray<godot::Dictionary> methods = script->get_script_method_list();
	for (int64_t index = 0; index < methods.size(); ++index) {
		const godot::Dictionary described = methods[index];
		if (is_public(described)) {
			add_once(api, godot::String("func ") + signature_of(described) + godot::String(" -> ") +
							type_of(described.get("return", godot::Dictionary()), "void"));
		}
	}
	return api;
}

godot::Dictionary GubbinsRewriteEvidence::to_dictionary() const {
	godot::Dictionary bundle = GubbinsEvidence::to_dictionary();
	bundle["advice"] = advice_.is_valid() ? advice_->to_dictionary() : godot::Dictionary();
	bundle["source_lines"] = source_lines_;
	bundle["public_api"] = public_api_;
	return bundle;
}

} // namespace gubbins
