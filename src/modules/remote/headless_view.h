#pragma once

#include <optional>

#include <godot_cpp/variant/vector2i.hpp>

namespace gubbins::remote {

/// The size of the window of a game that has none. The engine gives it 64 x 64 pixels, whatever the project says, so its
/// controls lie outside the view and no click finds them.
class HeadlessView {
public:
	/// Gives a game without a window the size that its window would have, once the engine is ready and before any node of the
	/// game is in the tree. A size that the game sets itself stays.
	static void take_project_size();
	/// The size of the window now, or nothing for a game with a window.
	static std::optional<godot::Vector2i> size();
	/// Whether that is the size of the window in the project. Only after `take_project_size`.
	static bool has_project_size();

private:
	static void on_startup();

	static godot::Vector2i wanted_;
};

} // namespace gubbins::remote
