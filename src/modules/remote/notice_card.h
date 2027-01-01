#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "core/draw/canvas_item.h"
#include "modules/remote/top_canvas.h"

namespace gubbins::remote {

/// A small card at the top of the game's main window, with a word for the person at the game. Several cards stand one below the
/// other, the oldest at the top. It wears the suite's own theme, and has the same size on the screen however the project
/// stretches its window. It is made of the renderer's own items: the game gets no node and no input is taken. A game without
/// a window has none. The main thread's.
class NoticeCard {
public:
	struct Text {
		godot::String title;
		std::vector<godot::String> lines;
		/// Less prominent, below the others. It can be empty.
		godot::String note;
	};

	NoticeCard() = default;
	~NoticeCard() { hide(); }
	NoticeCard(const NoticeCard &) = delete;
	NoticeCard &operator=(const NoticeCard &) = delete;

	/// Shows the card with `text`, or writes the one that is shown again.
	void show(Text text);
	/// Writes it again where the window has another size or the suite another look now. Costs only that comparison else.
	void fit();
	void hide();

private:
	/// What the card was written for.
	struct Look {
		godot::Vector2 view;
		godot::Vector2 stretch;
		std::uint64_t theme = 0;

		bool operator==(const Look &) const = default;
	};

	/// The window as it is now, or nothing where it went.
	std::optional<Look> look() const;
	void write(const Look &look);
	/// Puts each card that is shown below the one before it.
	static void arrange();

	Text text_;
	// Before the card, which is freed first.
	std::optional<TopCanvas> canvas_;
	draw::CanvasItem card_;
	std::optional<Look> written_;
	/// In pixels of the screen.
	godot::Vector2 size_;
	float pixels_ = 1.0F;
};

} // namespace gubbins::remote
