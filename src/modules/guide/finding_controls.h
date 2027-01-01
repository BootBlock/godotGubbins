#pragma once

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/h_box_container.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/scroll_container.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/core/binder_common.hpp>
#include <godot_cpp/variant/string.hpp>

namespace gubbins {

// The controls that the findings view and its rows are made of, each named `name`.

/// A label on one line.
godot::Label *new_label(const godot::String &name);
/// A label that takes the width it is given and breaks its text into lines.
godot::Label *new_text(const godot::String &name);
/// A pane that scrolls down only.
godot::ScrollContainer *new_pane(const godot::String &name);
godot::VBoxContainer *new_column(const godot::String &name);
/// A line of a row: its parts side by side, letting the pointer through to the row's button below.
godot::HBoxContainer *new_line(const godot::String &name);
/// A badge: a short word on a tinted fill, centred on its line.
godot::Label *new_badge(const godot::String &name, godot::BitField<godot::Control::SizeFlags> vertical);

} // namespace gubbins
