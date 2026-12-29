#pragma once

#include <godot_cpp/variant/string.hpp>

namespace gubbins {

class GubbinsHost;

/// What `expression`, a figure's id or `slope(<id>, <window>)`, is called for a person: "Process mean", "Process budget",
/// "Objects, change over 30 s". The expression itself where it is anything else. In the player's language.
godot::String figure_name(const godot::String &expression, const GubbinsHost &host);

/// `value` of `expression` as a person reads it: in the figure's unit ("300", "2.00 ms", "20.0 KiB a second"), a setting
/// as "on" or "off", and "not measured" for a value that is not a number. A count that is a mean keeps its decimals. In
/// the player's language.
godot::String figure_value(const godot::String &expression, double value, const GubbinsHost &host);

/// The metric whose change a second `expression` is, or nothing where it is no such expression over one metric.
godot::String metric_of_slope(const godot::String &expression);

} // namespace gubbins
