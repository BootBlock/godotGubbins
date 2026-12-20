#pragma once

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/panel.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/tween.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include "core/motion.h"

namespace gubbins {

/// A layer that eases in and out over a control's rest look: a row's hover or selection, or a ghost button's hover.
/// It is a `Panel` styled by a theme type variation (so the theme, not the code, says how it looks), that fills its
/// parent, takes no input, and fades with the parent's motion: eased out on the kind's curve, at once with reduced
/// motion. The tween is the layer's own, killed when the layer is shown or hidden again and run to its end by `finish`;
/// a layer at rest runs nothing.
///
/// The shared hover of the suite's views: rows and ghost buttons take it, so no control fades its hover in code of its
/// own. Theme-only controls (a plain `Button`) keep their instant states.
class EasedLayer {
public:
	/// Makes the layer, a child of `parent` named `name` of type variation `variation`, hidden. `behind` draws it
	/// before the parent's own drawing (under a button's text and icon); otherwise it is drawn in child order. A
	/// `parent` that is a container sizes the layer itself; any other gets it anchored to its full rect.
	godot::Panel *build(godot::Control &parent, const godot::StringName &variation, const godot::String &name,
			bool behind);

	/// Shows or hides the layer, eased with `in` or `out` when `ease` (else at once). Nothing when it is already so.
	void set_shown(bool shown, motion::Kind in, motion::Kind out, bool ease = true);
	/// The hover's ease: in quickly, out a little slower.
	void hover(bool hovered) { set_shown(hovered, motion::Kind::HOVER_IN, motion::Kind::HOVER_OUT); }
	bool is_shown() const { return shown_; }
	/// Ends its easing at its end value at once.
	void finish() { motion::finish(tween_); }
	godot::Panel *get_layer() const { return layer_; }

private:
	godot::Panel *layer_ = nullptr;
	godot::Ref<godot::Tween> tween_;
	bool shown_ = false;
};

/// Gives `badge` the theme type variation `variation` (a status badge's) and its text `text` (a palette role's colour,
/// kept as an override unless `text_themed`, when the theme's colour for the variation stands). With `ease` (a badge
/// whose state changed while shown) its fill, edge and text ease from what it shows now to the new look (`COLOUR`),
/// on a copy of the new style box that is taken away at the end, so the theme styles it again; otherwise it changes at
/// once. `held` is the badge's tween of that change.
void restyle_badge(godot::Label &badge, const godot::StringName &variation, const godot::Color &text, bool text_themed,
		godot::Ref<godot::Tween> &held, bool ease);

} // namespace gubbins
