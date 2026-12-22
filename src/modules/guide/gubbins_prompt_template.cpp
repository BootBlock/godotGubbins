#include "modules/guide/gubbins_prompt_template.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>

#include "core/load_resource.h"
#include "core/project_setting.h"
#include "core/text.h"
#include "modules/guide/guide_settings.h"

namespace gubbins {

void GubbinsPromptTemplate::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	using godot::PropertyInfo;
	using godot::Variant;
	ClassDB::bind_method(D_METHOD("set_kind", "kind"), &GubbinsPromptTemplate::set_kind);
	ClassDB::bind_method(D_METHOD("get_kind"), &GubbinsPromptTemplate::get_kind);
	ClassDB::bind_method(D_METHOD("set_text", "text"), &GubbinsPromptTemplate::set_text);
	ClassDB::bind_method(D_METHOD("get_text"), &GubbinsPromptTemplate::get_text);
	ClassDB::bind_method(D_METHOD("set_cut_order", "order"), &GubbinsPromptTemplate::set_cut_order);
	ClassDB::bind_method(D_METHOD("get_cut_order"), &GubbinsPromptTemplate::get_cut_order);
	ClassDB::bind_method(D_METHOD("get_problems"), &GubbinsPromptTemplate::get_problems);
	ClassDB::bind_static_method("GubbinsPromptTemplate", D_METHOD("configured"), &GubbinsPromptTemplate::configured);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "kind", godot::PROPERTY_HINT_ENUM, "Finding,Rewrite"), "set_kind",
			"get_kind");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "text", godot::PROPERTY_HINT_MULTILINE_TEXT), "set_text", "get_text");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "cut_order"), "set_cut_order", "get_cut_order");
	BIND_ENUM_CONSTANT(KIND_FINDING);
	BIND_ENUM_CONSTANT(KIND_REWRITE);
}

void GubbinsPromptTemplate::set_kind(Kind kind) {
	if (kind == kind_) {
		return;
	}
	ERR_FAIL_COND_MSG(kind != KIND_FINDING && kind != KIND_REWRITE, "GubbinsPromptTemplate: there is no such kind.");
	kind_ = kind;
	parse();
	emit_changed();
}

void GubbinsPromptTemplate::parse() {
	faults_.clear();
	guide::parse_template(utf8_of(text_), static_cast<guide::TemplateKind>(kind_), parsed_, faults_);
}

void GubbinsPromptTemplate::set_text(const godot::String &text) {
	text_ = text;
	parse();
	emit_changed();
}

void GubbinsPromptTemplate::set_cut_order(const godot::PackedStringArray &order) {
	cut_order_ = order;
	cut_names_.clear();
	for (const godot::String &name : order) {
		cut_names_.push_back(utf8_of(name));
	}
	emit_changed();
}

godot::PackedStringArray GubbinsPromptTemplate::get_problems() const {
	godot::PackedStringArray lines;
	for (const guide::TemplateFault &fault : faults_) {
		lines.push_back("text, " + string_of(fault.message()));
	}
	for (const std::string &name : cut_names_) {
		if (!guide::is_placeholder(name, static_cast<guide::TemplateKind>(kind_)) || name == guide::CUT_NOTICE) {
			lines.push_back("cut_order: '" + string_of(name) + "' is not a placeholder that can be cut");
		}
	}
	return lines;
}

godot::Ref<GubbinsPromptTemplate> GubbinsPromptTemplate::configured() {
	const godot::String named = read_setting(PROMPT_TEMPLATE_SETTING, godot::String());
	const godot::String path = named.strip_edges().is_empty() ? godot::String(DEFAULT_PROMPT_TEMPLATE) : named;
	const godot::Ref<GubbinsPromptTemplate> loaded = load_if_exists<GubbinsPromptTemplate>(path);
	ERR_FAIL_COND_V_MSG(loaded.is_null(), loaded,
			"godotGubbins: the prompt template " + path + " does not exist or is not a GubbinsPromptTemplate.");
	return loaded;
}

} // namespace gubbins
