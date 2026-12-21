#include "modules/guide/gubbins_scripted_rewrite_source.h"

#include <algorithm>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace gubbins {

namespace {

/// The text `name` of `texts`, empty where it has none.
godot::String text_named(const godot::Dictionary &texts, const char *name) {
	const godot::Variant value = texts.get(name, godot::String());
	return value;
}

/// The list `name` of `texts`, empty where it has none.
godot::PackedStringArray list_named(const godot::Dictionary &texts, const char *name) {
	const godot::Variant value = texts.get(name, godot::PackedStringArray());
	return value;
}

} // namespace

void GubbinsScriptedRewriteSource::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("set_advice", "finding", "state", "texts"), &GubbinsScriptedRewriteSource::set_advice,
			DEFVAL(godot::Dictionary()));
	ClassDB::bind_method(D_METHOD("set_prepared", "finding", "evidence", "builder"),
			&GubbinsScriptedRewriteSource::set_prepared);
	ClassDB::bind_method(D_METHOD("set_serving", "serving"), &GubbinsScriptedRewriteSource::set_serving);
	ClassDB::bind_method(D_METHOD("is_serving"), &GubbinsScriptedRewriteSource::is_serving);
	ClassDB::bind_method(D_METHOD("get_watch_count", "diagnosis"), &GubbinsScriptedRewriteSource::get_watch_count);
	ClassDB::bind_method(D_METHOD("get_ask_count"), &GubbinsScriptedRewriteSource::get_ask_count);
	ClassDB::bind_method(D_METHOD("install"), &GubbinsScriptedRewriteSource::install_scripted);
	ClassDB::bind_method(D_METHOD("uninstall"), &GubbinsScriptedRewriteSource::uninstall_scripted);
	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::BOOL, "serving"), "set_serving", "is_serving");
	BIND_ENUM_CONSTANT(STATE_NONE);
	BIND_ENUM_CONSTANT(STATE_GATHERING);
	BIND_ENUM_CONSTANT(STATE_READY);
	BIND_ENUM_CONSTANT(STATE_UNKNOWN);
	BIND_ENUM_CONSTANT(STATE_NOT_WORTH_IT);
}

GubbinsScriptedRewriteSource::Entry &GubbinsScriptedRewriteSource::entry_of(const godot::Ref<GubbinsFinding> &finding) {
	for (Entry &entry : entries_) {
		if (entry.finding == finding) {
			return entry;
		}
	}
	Entry &entry = entries_.emplace_back();
	entry.finding = finding;
	return entry;
}

void GubbinsScriptedRewriteSource::set_advice(
		const godot::Ref<GubbinsFinding> &finding, State state, const godot::Dictionary &texts) {
	ERR_FAIL_COND_MSG(finding.is_null(), "GubbinsScriptedRewriteSource: advice needs a finding.");
	Advice advice;
	advice.state = static_cast<AdviceState>(state);
	advice.reason = text_named(texts, "reason");
	advice.hot_path = text_named(texts, "hot_path");
	advice.recommended = text_named(texts, "recommended");
	advice.strength = text_named(texts, "strength");
	advice.gain = text_named(texts, "gain");
	advice.steps = list_named(texts, "steps");
	advice.why_not = list_named(texts, "why_not");
	advice.sources = list_named(texts, "sources");
	entry_of(finding).advice = advice;
	announce_changed(finding);
}

void GubbinsScriptedRewriteSource::set_prepared(const godot::Ref<GubbinsFinding> &finding,
		const godot::Ref<GubbinsEvidence> &evidence, const godot::Ref<GubbinsPromptBuilder> &builder) {
	ERR_FAIL_COND_MSG(finding.is_null(), "GubbinsScriptedRewriteSource: a prompt needs a finding.");
	entry_of(finding).prepared = Prepared{ evidence, builder };
}

int64_t GubbinsScriptedRewriteSource::get_watch_count(const godot::Ref<GubbinsDiagnosis> &diagnosis) const {
	return static_cast<int64_t>(std::count(watched_.begin(), watched_.end(), diagnosis));
}

void GubbinsScriptedRewriteSource::install_scripted() {
	const godot::Ref<GubbinsRewriteSource> self(this);
	if (get_installed() != self) {
		replaced_ = get_installed();
		install(self);
	}
}

void GubbinsScriptedRewriteSource::uninstall_scripted() {
	if (get_installed() == godot::Ref<GubbinsRewriteSource>(this)) {
		install(replaced_);
	}
	replaced_.unref();
}

void GubbinsScriptedRewriteSource::watch(const godot::Ref<GubbinsDiagnosis> &diagnosis) {
	watched_.push_back(diagnosis);
}

void GubbinsScriptedRewriteSource::unwatch(const godot::Ref<GubbinsDiagnosis> &diagnosis) {
	const auto found = std::find(watched_.begin(), watched_.end(), diagnosis);
	if (found != watched_.end()) {
		watched_.erase(found);
	}
}

GubbinsRewriteSource::Advice GubbinsScriptedRewriteSource::advice_for(const godot::Ref<GubbinsFinding> &finding) const {
	++asks_;
	for (const Entry &entry : entries_) {
		if (entry.finding == finding) {
			return entry.advice;
		}
	}
	return Advice{};
}

GubbinsRewriteSource::Prepared GubbinsScriptedRewriteSource::prepare(const godot::Ref<GubbinsFinding> &finding) {
	for (const Entry &entry : entries_) {
		if (entry.finding == finding) {
			return entry.prepared;
		}
	}
	return Prepared{};
}

} // namespace gubbins
