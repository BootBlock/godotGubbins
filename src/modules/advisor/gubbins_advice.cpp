#include "modules/advisor/gubbins_advice.h"

#include <array>
#include <cmath>
#include <cstddef>

#include <godot_cpp/core/class_db.hpp>

#include "core/gubbins_host.h"
#include "core/logic/value_format.h"
#include "core/text.h"
#include "modules/advisor/sentence_text.h"

namespace gubbins {

namespace {

/// The words of each strength, by `advisor::Strength`.
constexpr std::array<const char *, 4> STRENGTH_TEXTS{ "not worth it", "maybe", "strong", "not known" };

/// Each rule's title and its text, in the language of the host.
godot::PackedStringArray titled(const std::vector<GubbinsAdvice::NamedRule> &rules) {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	godot::PackedStringArray lines;
	for (const GubbinsAdvice::NamedRule &rule : rules) {
		lines.push_back(host->translate(godot::StringName(string_of(rule.title))) + godot::String(": ") +
				sentence_text(**host, rule.text));
	}
	return lines;
}

} // namespace

void GubbinsAdvice::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("get_hot_path"), &GubbinsAdvice::get_hot_path);
	ClassDB::bind_method(D_METHOD("get_script_path"), &GubbinsAdvice::get_script_path);
	ClassDB::bind_method(D_METHOD("get_first_line"), &GubbinsAdvice::get_first_line);
	ClassDB::bind_method(D_METHOD("get_last_line"), &GubbinsAdvice::get_last_line);
	ClassDB::bind_method(D_METHOD("get_place"), &GubbinsAdvice::get_place);
	ClassDB::bind_method(D_METHOD("has_rewrite"), &GubbinsAdvice::has_rewrite);
	ClassDB::bind_method(D_METHOD("get_target"), &GubbinsAdvice::get_target);
	ClassDB::bind_method(D_METHOD("get_recommended"), &GubbinsAdvice::get_recommended);
	ClassDB::bind_method(D_METHOD("get_rule_id"), &GubbinsAdvice::get_rule_id);
	ClassDB::bind_method(D_METHOD("get_guidance_id"), &GubbinsAdvice::get_guidance_id);
	ClassDB::bind_method(D_METHOD("get_why"), &GubbinsAdvice::get_why);
	ClassDB::bind_method(D_METHOD("get_strength"), &GubbinsAdvice::get_strength);
	ClassDB::bind_method(D_METHOD("get_strength_text"), &GubbinsAdvice::get_strength_text);
	ClassDB::bind_method(D_METHOD("get_confidence"), &GubbinsAdvice::get_confidence);
	ClassDB::bind_method(D_METHOD("get_confidence_text"), &GubbinsAdvice::get_confidence_text);
	ClassDB::bind_method(D_METHOD("get_step_names"), &GubbinsAdvice::get_step_names);
	ClassDB::bind_method(D_METHOD("get_steps"), &GubbinsAdvice::get_steps);
	ClassDB::bind_method(D_METHOD("get_why_not"), &GubbinsAdvice::get_why_not);
	ClassDB::bind_method(D_METHOD("get_gain"), &GubbinsAdvice::get_gain);
	ClassDB::bind_method(D_METHOD("get_sources"), &GubbinsAdvice::get_sources);
	ClassDB::bind_method(D_METHOD("get_figures"), &GubbinsAdvice::get_figures);
	ClassDB::bind_method(D_METHOD("to_dictionary"), &GubbinsAdvice::to_dictionary);
	BIND_CONSTANT(NO_TARGET);
	BIND_ENUM_CONSTANT(STRENGTH_NOT_WORTH_IT);
	BIND_ENUM_CONSTANT(STRENGTH_MAYBE);
	BIND_ENUM_CONSTANT(STRENGTH_STRONG);
	BIND_ENUM_CONSTANT(STRENGTH_NOT_KNOWN);
}

godot::Ref<GubbinsAdvice> GubbinsAdvice::of(Content held) {
	godot::Ref<GubbinsAdvice> advice;
	advice.instantiate();
	advice->content_ = std::move(held);
	return advice;
}

godot::String GubbinsAdvice::get_hot_path() const {
	return string_of(content_.hot_path);
}

godot::String GubbinsAdvice::get_script_path() const {
	return string_of(content_.script_path);
}

godot::String GubbinsAdvice::get_place() const {
	const godot::String name = string_of(content_.hot_path);
	if (!has_place()) {
		return name;
	}
	return GubbinsHost::get_installed()->translate_filled("{name} ({path}, lines {first} to {last})",
			{ { "name", name }, { "path", string_of(content_.script_path) },
					{ "first", godot::String::num_int64(get_first_line()) },
					{ "last", godot::String::num_int64(get_last_line()) } });
}

int64_t GubbinsAdvice::get_target() const {
	return has_rewrite() ? static_cast<int64_t>(content_.recommended->target) : NO_TARGET;
}

godot::String GubbinsAdvice::get_recommended() const {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	if (has_rewrite()) {
		return host->translate(godot::StringName(string_of(content_.recommended->title)));
	}
	return host->translate(content_.strength == advisor::Strength::NOT_KNOWN ? "Not known" : "No rewrite");
}

godot::String GubbinsAdvice::get_rule_id() const {
	return has_rewrite() ? string_of(content_.recommended->id) : godot::String();
}

godot::StringName GubbinsAdvice::get_guidance_id() const {
	return has_rewrite() ? godot::StringName(string_of(content_.recommended->guidance_id)) : godot::StringName();
}

godot::String GubbinsAdvice::get_why() const {
	return sentence_text(**GubbinsHost::get_installed(), content_.why);
}

godot::String GubbinsAdvice::get_strength_text() const {
	return GubbinsHost::get_installed()->translate(STRENGTH_TEXTS[static_cast<std::size_t>(content_.strength)]);
}

godot::String GubbinsAdvice::get_confidence_text() const {
	return std::isnan(content_.confidence) ?
			GubbinsHost::get_installed()->translate("none") :
			value_text(content_.confidence * 100.0, logic::ValueUnit::PERCENT, 0);
}

godot::PackedStringArray GubbinsAdvice::get_step_names() const {
	godot::PackedStringArray names;
	for (const NamedRule &step : content_.steps) {
		names.push_back(string_of(advisor::step_name(step.step)));
	}
	return names;
}

godot::PackedStringArray GubbinsAdvice::get_steps() const {
	return titled(content_.steps);
}

godot::PackedStringArray GubbinsAdvice::get_why_not() const {
	return titled(content_.lost);
}

godot::String GubbinsAdvice::get_gain() const {
	return sentence_text(**GubbinsHost::get_installed(), content_.gain);
}

godot::PackedStringArray GubbinsAdvice::get_sources() const {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	godot::PackedStringArray lines;
	for (const advisor::Sentence &source : content_.sources) {
		lines.push_back(sentence_text(**host, source));
	}
	return lines;
}

godot::Dictionary GubbinsAdvice::get_figures() const {
	godot::Dictionary figures;
	for (const auto &[id, value] : content_.figures) {
		figures[string_of(id)] = value;
	}
	return figures;
}

godot::Dictionary GubbinsAdvice::to_dictionary() const {
	godot::Dictionary figures;
	for (const auto &[id, value] : content_.figures) {
		figures[string_of(id)] = std::isfinite(value) ? godot::Variant(value) : godot::Variant();
	}
	godot::Dictionary advice;
	advice["hot_path"] = get_hot_path();
	advice["script"] = get_script_path();
	advice["first_line"] = get_first_line();
	advice["last_line"] = get_last_line();
	advice["target"] = has_rewrite() ? string_of(advisor::target_name(content_.recommended->target)) : godot::String();
	advice["rule_id"] = get_rule_id();
	advice["recommended"] = get_recommended();
	advice["why"] = get_why();
	advice["strength"] = get_strength_text();
	advice["confidence"] =
			std::isfinite(content_.confidence) ? godot::Variant(content_.confidence) : godot::Variant();
	advice["steps"] = get_steps();
	advice["why_not"] = get_why_not();
	advice["gain"] = get_gain();
	advice["sources"] = get_sources();
	advice["figures"] = figures;
	return advice;
}

} // namespace gubbins
