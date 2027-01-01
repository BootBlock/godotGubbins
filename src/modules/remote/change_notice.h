#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <godot_cpp/variant/vector2.hpp>

#include "core/draw/canvas_item.h"
#include "modules/remote/top_canvas.h"

namespace gubbins::remote {

/// A small card at the top of the game's main window while an agent's change stays: what is changed, and when it goes
/// back. It wears the suite's own theme. It is made of the renderer's own items: the game gets no node and no input is
/// taken. A game without a window has none.
class ChangeNotice {
public:
	/// `lines` tells the changes, a line each. Their strings of the game are marked (`marked_string`).
	void show(const std::vector<std::string> &lines, std::int64_t left_s);
	/// Writes the card again where its time reads otherwise now, or the window has another size. Costs only that comparison else.
	void tell(std::int64_t left_s);
	void hide();

private:
	/// What the card was written for.
	struct Written {
		std::int64_t left = 0;
		bool is_minutes = false;
		godot::Vector2 view;
		godot::Vector2 stretch;

		bool operator==(const Written &) const = default;
	};

	void write(const Written &next);

	std::vector<std::string> lines_;
	// Before the card, which is freed first.
	std::optional<TopCanvas> canvas_;
	draw::CanvasItem card_;
	std::optional<Written> written_;
};

} // namespace gubbins::remote
