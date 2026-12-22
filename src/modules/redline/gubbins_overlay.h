#pragma once

#include <godot_cpp/classes/ref.hpp>

#include "core/draw/canvas_item.h"
#include "modules/redline/gubbins_board.h"
#include "modules/redline/gubbins_pins.h"

namespace gubbins {

/// Redline's compact overlay: the pinned figures only, in a corner of the screen inside its safe area, never taking
/// the mouse. Add it to a `CanvasLayer`; it sizes and places itself, and slides in from the side of its corner as it is
/// shown.
class GubbinsOverlay : public GubbinsBoard {
	GDCLASS(GubbinsOverlay, GubbinsBoard)

protected:
	static void _bind_methods();

public:
	enum Corner {
		CORNER_TOP_LEFT,
		CORNER_TOP_RIGHT,
		CORNER_BOTTOM_LEFT,
		CORNER_BOTTOM_RIGHT,
	};

	GubbinsOverlay();

	void set_corner(Corner corner);
	Corner get_corner() const { return corner_; }
	/// Its distance from the safe area's edges, in the board's units.
	void set_margin(float margin);
	float get_margin() const { return margin_; }

protected:
	void place_rows() override;
	float default_padding() const override { return 12.0f; }
	Rhythm default_rhythm() const override { return Rhythm{ 20.0f, 36.0f, 16.0f }; }
	float open_from() const override;
	void on_activating() override;
	void on_active_changed(bool active) override;
	void on_pins_changed() override;

private:
	void on_viewport_resized();
	/// The part of the viewport the display's safe area covers.
	godot::Rect2 safe_area() const;

	Corner corner_ = CORNER_TOP_RIGHT;
	float margin_ = 8.0f;
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsOverlay::Corner);
