#pragma once

#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include "core/gubbins_host.h"
#include "core/text.h"
#include "modules/advisor/logic/sentence.h"

namespace gubbins {

/// `sentence` in the language of `host`: its key translated, then filled, as `GubbinsHost::translate_filled` does.
inline godot::String sentence_text(const GubbinsHost &host, const advisor::Sentence &sentence) {
	if (sentence.empty()) {
		return godot::String();
	}
	godot::Dictionary values;
	for (const advisor::Sentence::Value &value : sentence.values) {
		const godot::String text = string_of(value.text);
		values[string_of(value.name)] = value.translated ? host.translate(godot::StringName(text)) : text;
	}
	return host.translate(godot::StringName(string_of(sentence.key))).format(values);
}

} // namespace gubbins
