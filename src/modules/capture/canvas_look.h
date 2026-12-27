#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string_name.hpp>

namespace godot {
class CanvasItem;
class Control;
class Node;
} // namespace godot

namespace gubbins::capture {

/// What a look at one node finds of what it draws itself.
enum class Look : std::uint8_t {
	NOTHING, ///< It draws nothing.
	SEEN, ///< It draws in view.
	OUT_OF_VIEW, ///< All it draws is hidden or out of view.
	UNTOLD, ///< It may draw, and where cannot be told.
};

/// Tells whether what a canvas item draws itself (its children apart) is in its viewport's visible rectangle, from the
/// bounds its class gives: a `Control`'s rectangle, a sprite's frame, a polygon's or a line's points, a mesh's box, the
/// particles' visibility rectangle. A class known to draw nothing draws nothing; any other class, an extension's among
/// them, is not told, nor is an item out of view that draws by hand (`_draw`, or a listener of its `draw` signal), whose
/// bounds only the renderer knows and gives to no exported game.
///
/// On the main thread only. The names it compares are made once, with it.
class CanvasLook {
public:
	CanvasLook();

	/// What `item`, inside the tree, draws.
	Look at(godot::CanvasItem &item) const;
	/// Whether a node around `node` draws it at places its own transform does not say: one that repeats what is in it
	/// (`Parallax2D`, `ParallaxLayer`), or a `Control` moved for its looks alone. So too where more nodes than
	/// `MAX_AROUND` are around it in its viewport.
	bool drawn_elsewhere(const godot::Node &node) const;

private:
	/// The most nodes around an item that are looked at.
	static constexpr std::size_t MAX_AROUND = 64;
	/// The most points of a polygon or a line that are looked at.
	static constexpr std::int64_t MAX_POINTS = 1024;

	/// How the bounds of what a class draws are told.
	enum class Kind : std::uint8_t {
		NOTHING, ///< It draws nothing itself.
		SPRITE,
		ANIMATED_SPRITE,
		POLYGON,
		LINE,
		MESH,
		MULTIMESH,
		PARTICLES,
		PARALLAX_2D, ///< It draws nothing itself, and may repeat what is in it.
		PARALLAX_LAYER, ///< The same.
		UNTOLD,
	};
	struct Named {
		godot::StringName name;
		Kind kind;
	};
	struct Entry {
		const char *name;
		Kind kind;
	};
	/// Every engine class whose bounds are told; an item of any other class is `UNTOLD`.
	static const Entry CLASSES[];

	/// How the bounds of `item`, which is no `Control`, are told.
	Kind kind_of(const godot::CanvasItem &item) const;
	/// Whether `item` has something to draw that its class does not say.
	bool draws_by_hand(const godot::CanvasItem &item) const;
	Look at_control(godot::Control &control) const;
	/// The bounds `item`, of `kind`, draws in, in its own space; nothing where they cannot be told.
	static std::optional<godot::Rect2> bounds_of(const godot::CanvasItem &item, Kind kind);
	/// Whether `item`, of `kind`, repeats what is in it.
	static bool repeats(const godot::CanvasItem &item, Kind kind);

	std::vector<Named> kinds_;
	godot::StringName draw_method_;
	godot::StringName draw_signal_;
};

} // namespace gubbins::capture
