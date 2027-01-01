#pragma once

#include <cstdint>

#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/button_group.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/panel_container.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/tween.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/string.hpp>

#include "modules/diagnose/gubbins_finding.h"
#include "modules/guide/eased_layer.h"

namespace gubbins {

/// A finding's place in the list: standing, then resolved, then verified.
enum FindingState : std::uint8_t { STATE_STANDING, STATE_RESOLVED, STATE_VERIFIED, STATE_NONE };
/// The part of a row a tooltip is for.
enum FindingPart : std::uint8_t { HOVER_SELECT, HOVER_COPY, HOVER_REWRITE };

/// One row of the pool of the findings view and what it shows now, so a row is written only when that changes.
struct FindingRow {
	/// The row's place in the list, whose height a new finding's row eases open.
	godot::Control *slot = nullptr;
	/// The row itself: its rest surface, the layers it eases in over it, and its lines.
	godot::PanelContainer *box = nullptr;
	EasedLayer hover;
	EasedLayer selected;
	/// The whole row, as one button: it selects the finding, and takes the keyboard's focus.
	godot::Button *select = nullptr;
	godot::Label *severity = nullptr;
	godot::Label *title = nullptr;
	/// The cost's figure and its unit, apart so the figure aligns and the unit stays quiet.
	godot::Label *cost = nullptr;
	godot::Label *unit = nullptr;
	godot::Label *state = nullptr;
	/// The finding's metadata: its rule, area, moments, evidence and verdict, on one line.
	godot::Label *meta = nullptr;
	godot::Button *copy = nullptr;
	/// Shown only while the finding's rewrite advice is ready.
	godot::Button *rewrite = nullptr;
	EasedLayer copy_hover;
	EasedLayer rewrite_hover;
	godot::Ref<godot::Tween> severity_motion;
	godot::Ref<godot::Tween> state_motion;
	godot::Ref<godot::Tween> reveal_fade;
	godot::Ref<godot::Tween> reveal_height;
	/// How much of the row's height its slot shows: 1 at rest, from 0 while a new finding's row opens.
	double reveal = 1.0;
	godot::Ref<GubbinsFinding> shown;
	FindingState shown_state = STATE_NONE;
	int64_t shown_cost = 0;
	uint64_t shown_wording = 0;
	uint64_t shown_advice = 0;

	/// What the view does on the row: each call ends with the row's place in the list.
	struct Calls {
		godot::Callable entered;
		godot::Callable exited;
		godot::Callable resized;
		godot::Callable selected;
		godot::Callable copied;
		godot::Callable rewritten;
		/// The pointer came over a part, which the call names after the row.
		godot::Callable hovered;
		/// The pointer came over an action, or left it: the call names the part and which of the two.
		godot::Callable action_hovered;
	};

	/// Makes its controls in `list`, as the row at `index`, its button one of `group`.
	void build(godot::Control &list, int64_t index, const godot::Ref<godot::ButtonGroup> &group, const Calls &calls);

private:
	/// Makes an action in `parent`: a quiet button that calls `pressed`, whose hover is `layer`.
	static godot::Button *add_action(godot::Control &parent, EasedLayer &layer, const godot::String &name, FindingPart part,
			const godot::Callable &pressed, int64_t index, const Calls &calls);
};

} // namespace gubbins
