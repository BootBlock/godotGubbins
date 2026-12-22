#pragma once

#include <array>
#include <cstdint>

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/tween.hpp>

namespace gubbins::motion {

/// Each kind of change the suite's views ease: the one authority on how long each takes and its curve. Every curve
/// eases out (fast at the start, slow into the end), which reads as a direct answer to the user.
enum class Kind : std::uint8_t {
	HOVER_IN,
	HOVER_OUT,
	TAB_CONTENT,
	TAB_INDICATOR,
	OPEN,
	CLOSE,
	ROW_EXPAND,
	ROW_COLLAPSE,
	COLOUR,
	NEW_ROW,
	GRAPH_SCALE,
	KIND_MAX,
};

/// What a tween changes: a fade (opacity or colour), which reduced motion keeps short, or movement (place, size,
/// scale, turn), which reduced motion drops.
enum class Channel : std::uint8_t {
	FADE,
	MOVE,
};

/// How a kind eases: its time with full motion, its curve, and the time of its fade with reduced motion (0: at once).
struct Spec {
	double seconds;
	godot::Tween::TransitionType transition;
	double reduced_fade_seconds;
};

inline constexpr std::array<Spec, static_cast<std::size_t>(Kind::KIND_MAX)> SPECS{ {
		{ 0.09, godot::Tween::TRANS_CUBIC, 0.0 }, // HOVER_IN
		{ 0.15, godot::Tween::TRANS_CUBIC, 0.0 }, // HOVER_OUT
		{ 0.16, godot::Tween::TRANS_QUART, 0.08 }, // TAB_CONTENT
		{ 0.20, godot::Tween::TRANS_QUART, 0.0 }, // TAB_INDICATOR
		{ 0.20, godot::Tween::TRANS_EXPO, 0.10 }, // OPEN
		{ 0.14, godot::Tween::TRANS_CUBIC, 0.0 }, // CLOSE
		{ 0.20, godot::Tween::TRANS_QUART, 0.0 }, // ROW_EXPAND
		{ 0.16, godot::Tween::TRANS_CUBIC, 0.0 }, // ROW_COLLAPSE
		{ 0.20, godot::Tween::TRANS_CUBIC, 0.0 }, // COLOUR
		{ 0.18, godot::Tween::TRANS_QUART, 0.08 }, // NEW_ROW
		{ 0.25, godot::Tween::TRANS_CUBIC, 0.0 }, // GRAPH_SCALE
} };

constexpr const Spec &spec(Kind kind) {
	return SPECS[static_cast<std::size_t>(kind)];
}

/// The seconds a `kind` change on `channel` takes now, with the installed host's motion setting: 0 means it jumps.
double seconds(Kind kind, Channel channel);

/// Starts a tween of `owner` for a `kind` change on `channel`, eased out on the kind's curve, after killing `held` (the
/// owner's last tween of that change), and keeps it in `held`. Answers null when the change jumps (its time is 0): the
/// caller then sets the end value at once. A tween runs only until it ends, so a view that is still costs nothing.
godot::Ref<godot::Tween> start(godot::Node &owner, godot::Ref<godot::Tween> &held, Kind kind, Channel channel);

/// Kills `held`, if it runs, so its change stops where it is.
void stop(godot::Ref<godot::Tween> &held);

/// Runs `held` to its end at once, callbacks and all, and lets it go: what a view does when it hides or leaves the
/// tree, so each change it shows again is at its end value, not frozen part way.
void finish(godot::Ref<godot::Tween> &held);

} // namespace gubbins::motion
