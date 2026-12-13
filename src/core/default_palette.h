#pragma once

#include <array>
#include <string_view>

namespace gubbins {

/// One named colour of the suite's default palette, as linear 0-1 channels.
struct PaletteEntry {
	std::string_view role;
	float r;
	float g;
	float b;
	float a;
};

/// The suite's default colour of each role: what a host that does not override `GubbinsHost._colour` shows. A role
/// not listed reads `FALLBACK`, a magenta no theme uses, so a missing role is seen at once.
inline constexpr std::array<PaletteEntry, 10> DEFAULT_PALETTE{ {
		{ "text", 0.92f, 0.93f, 0.95f, 1.0f },
		{ "text_muted", 0.62f, 0.65f, 0.70f, 1.0f },
		{ "background", 0.07f, 0.08f, 0.10f, 0.88f },
		{ "good", 0.38f, 0.85f, 0.47f, 1.0f },
		{ "warning", 0.98f, 0.76f, 0.25f, 1.0f },
		{ "bad", 0.96f, 0.33f, 0.31f, 1.0f },
		{ "graph_line", 0.40f, 0.74f, 0.98f, 1.0f },
		{ "graph_fill", 0.40f, 0.74f, 0.98f, 0.25f },
		{ "budget_line", 0.98f, 0.76f, 0.25f, 0.8f },
		{ "accent", 0.73f, 0.52f, 0.98f, 1.0f },
} };

inline constexpr PaletteEntry FALLBACK{ "", 1.0f, 0.0f, 1.0f, 1.0f };

/// The default entry of `role`, or `FALLBACK`.
constexpr const PaletteEntry &default_colour_of(std::string_view role) {
	for (const PaletteEntry &entry : DEFAULT_PALETTE) {
		if (entry.role == role) {
			return entry;
		}
	}
	return FALLBACK;
}

} // namespace gubbins
