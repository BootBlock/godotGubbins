#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include <godot_cpp/variant/plane.hpp>
#include <godot_cpp/variant/vector3.hpp>

#include "modules/capture/logic/frame_table.h"
#include "modules/capture/logic/scope_notes.h"

namespace godot {
class CanvasItem;
class Node;
class Node3D;
class VisualInstance3D;
} // namespace godot

namespace gubbins::capture {

/// Whether the objects a frame's calls worked for (`GubbinsScope.begin_for`) were seen as the frame ended, each judged
/// once a frame however many calls it had. On the main thread only, as it reads the scene tree. Its table is sized once
/// and reused, so a frame allocates nothing; a frame of more than `MAX_SUBJECTS` objects judges no more (`overflowed`).
///
/// Unseen is: freed (its id is looked up, never a pointer kept), a node out of the tree, or a node hidden there; a
/// `Node3D` with nothing it or its descendants draw inside the frustum of its viewport's camera and within its
/// visibility range (one that draws nothing at all is judged by its origin); a `Control` whose rectangle is outside the
/// visible rectangle of its viewport, and any other `CanvasItem` whose origin is. Not judged (`Sight::UNKNOWN`) are an
/// object that is no node, a node of neither kind, a `Node3D` whose viewport has no camera, and one with more
/// descendants than are looked at (`MAX_LOOKED`), none of the first of them seen.
class ScopeSight {
public:
	/// The most objects one frame judges.
	static constexpr std::size_t MAX_SUBJECTS = 8192;
	/// The most nodes (itself and its descendants, nearest first) looked at to judge one `Node3D`.
	static constexpr std::size_t MAX_LOOKED = 64;

	/// Whether the object of the instance id `subject` (never 0) has been freed: its id is looked up, never touched.
	static bool is_freed(std::uint64_t subject);

	/// Starts the next frame: every object is judged afresh.
	void next_frame();
	/// Whether the object of the instance id `subject` (never 0) is seen now.
	Sight of(std::uint64_t subject);

	/// Whether a frame had more objects than `MAX_SUBJECTS` since it was made.
	bool overflowed() const { return overflowed_; }

private:
	/// What one viewport's camera sees: its frustum, each plane facing out, and its place.
	struct View {
		std::uint64_t viewport = 0;
		bool has_camera = false;
		godot::Vector3 eye;
		std::array<godot::Plane, 6> planes;
	};

	Sight judge(std::uint64_t subject);
	Sight judge_3d(godot::Node3D &node);
	static Sight judge_2d(const godot::CanvasItem &item);
	/// The view of `node`'s viewport, worked out once a viewport a frame; null where it has no camera.
	const View *view_of(const godot::Node &node);
	static bool draws_in(const godot::VisualInstance3D &visual, const View &view);

	FrameTable<Sight> sights_{ MAX_SUBJECTS };
	/// The viewports met this frame; one past the last place is worked out again in it.
	std::array<View, 4> views_{};
	std::size_t view_count_ = 0;
	bool overflowed_ = false;
};

} // namespace gubbins::capture
