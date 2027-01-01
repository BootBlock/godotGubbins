#pragma once

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/core/object_id.hpp>

namespace godot {
class Window;
} // namespace godot

namespace gubbins {

/// Ends the experiment before the game can save a value of it as its own: as somebody asks to close the window, and as
/// the game quits. The engine tells the children of the root window of a close in their order, and takes them out of the
/// tree in the reverse one. So one of these is the first child and one the last, and the engine tells no other node
/// earlier. Both are internal, so the game's own count of its nodes stays as it is.
class GubbinsExperimentGuard : public godot::Node {
	GDCLASS(GubbinsExperimentGuard, godot::Node)

public:
	/// The two of one experiment.
	class Pair {
	public:
		Pair() = default;
		~Pair() { remove(); }
		Pair(const Pair &) = delete;
		Pair &operator=(const Pair &) = delete;

		void add(godot::Window &root);
		/// The engine frees them at the end of the frame, because one of them may be the caller.
		void remove();

	private:
		godot::ObjectID first_;
		godot::ObjectID last_;
	};

protected:
	static void _bind_methods() {}
	void _notification(int what);

private:
	bool is_on_ = true;
};

} // namespace gubbins
