#pragma once

#include <cstdint>
#include <optional>

#include "core/figures/figure_catalogue.h"

namespace gubbins {

/// What must be there, or the engine gives 0 or an old value for a figure.
enum class FigureNeed : std::uint8_t {
	NOTHING,
	RENDERER, ///< Without one, as in a game without a window, the engine gives 0.
	PICTURE, ///< Without a drawn frame, it is of none or of an old one.
};

/// Why the engine draws no frame.
enum class Undrawn : std::uint8_t {
	NO_WINDOW,
	MINIMISED,
};

FigureNeed need_of(const Figure &figure);

/// Why the engine draws nothing now, or nothing where it draws. The main thread's.
std::optional<Undrawn> undrawn_now();

/// Why a figure with `need` is not measured while the engine does not draw for the reason `undrawn`.
constexpr std::optional<Undrawn> why_not_measured(FigureNeed need, std::optional<Undrawn> undrawn) {
	const bool is_measured = need == FigureNeed::NOTHING || (need == FigureNeed::RENDERER && undrawn == Undrawn::MINIMISED);
	return is_measured ? std::nullopt : undrawn;
}

} // namespace gubbins
