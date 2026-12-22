#pragma once

#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "modules/guide/gubbins_guidance.h"

namespace gubbins {

class GubbinsHost;

/// The text of a guidance's parts as a prompt and the findings view both write them, every item through the host's
/// `translate`, so the two never word a guidance differently. A prompt writes a list as lines of text; the view lays
/// the same items out as controls.

/// `items`, already in the host's language, one a line, each "- item" or, when `numbered`, "1. item"; empty for none.
godot::String worded_list(const godot::PackedStringArray &items, bool numbered);

/// What a list of guidance says when it has no item.
inline constexpr const char *GUIDANCE_NONE = "None given.";

/// `items`, each through the host's `translate`: the items of a list as both a prompt and the findings view write it.
godot::PackedStringArray guidance_items(const GubbinsHost &host, const godot::PackedStringArray &items);

/// `fixes`, each its action and then its trade-off ("Bake the lights. Trade-off: ...").
godot::PackedStringArray guidance_fix_items(const GubbinsHost &host, const godot::TypedArray<GubbinsGuidanceFix> &fixes);

/// `items` one a line, each "- item" or, when `numbered`, "1. item"; "None given." for none.
godot::String guidance_list(const GubbinsHost &host, const godot::PackedStringArray &items, bool numbered);

/// `fixes` one a line, numbered, each its action and then its trade-off ("1. Bake the lights. Trade-off: ..."); "None
/// given." for none.
godot::String guidance_fixes(const GubbinsHost &host, const godot::TypedArray<GubbinsGuidanceFix> &fixes);

/// How the fix is verified: the verify clause `verify` after a sentence that says when it counts, as a Markdown code
/// block when `markdown`, else on a line of its own; with no clause, that the fix is done when the finding is no longer
/// raised.
godot::String guidance_verify(const GubbinsHost &host, const godot::String &verify, bool markdown);

} // namespace gubbins
