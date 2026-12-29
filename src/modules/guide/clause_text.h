#pragma once

#include <godot_cpp/variant/string.hpp>

namespace gubbins {

class GubbinsHost;

/// The clauses of a rule for a person: each condition on a line of its own, with the names and the units that the evidence
/// has ("Process mean: at most 7.20 ms (90 % of its budget)"), in the player's language. A clause that does not compile
/// is written as it is. A prompt has the clauses themselves, because an agent works with them.

/// When a rule with `trigger` raises its finding.
godot::String raised_in_words(const GubbinsHost &host, const godot::String &trigger);

/// When the fix of a finding is verified by `verify`, which takes the time of `trigger` where it names none; for an empty
/// `verify`, that the fix is done when the finding is no longer raised.
godot::String verified_in_words(const GubbinsHost &host, const godot::String &verify, const godot::String &trigger);

} // namespace gubbins
