#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace gubbins {

/// One named colour of a palette, as linear 0-1 channels.
struct PaletteEntry {
	std::string_view role;
	float r;
	float g;
	float b;
	float a;
};

/// Each colour that the suite draws with has a role, and each palette gives every role a colour.
inline constexpr std::size_t ROLES = 13;
using PaletteTable = std::array<PaletteEntry, ROLES>;

/// The suite's palettes, dark, light and high contrast, by `GubbinsHost::ColourScheme`. They are the suite's own, and a
/// game chooses one of them. A role that is not listed reads `FALLBACK`, a magenta that no palette uses, so a missing
/// role is seen at once.
///
/// In the dark one `text` and `background` are #EBEDF2 and #12141A; the background is all but opaque (0.97), so the scene
/// never shows through text. A value is drawn in `text`, and in `warning` or `bad` only past its budget's warning share
/// or its budget; `good` is for what is good news in itself. `accent` marks interaction alone (the selected tab, focus),
/// and `budget_line` is the only coloured reference line of a graph; its grid is faint.
inline constexpr std::array<PaletteTable, 3> PALETTES{ {
		// Dark.
		{ {
				{ "text", 0.922f, 0.929f, 0.949f, 1.0f },
				{ "text_muted", 0.62f, 0.65f, 0.70f, 1.0f },
				{ "background", 0.071f, 0.078f, 0.102f, 0.97f },
				{ "good", 0.38f, 0.85f, 0.47f, 1.0f },
				{ "warning", 0.98f, 0.76f, 0.25f, 1.0f },
				{ "bad", 0.96f, 0.33f, 0.31f, 1.0f },
				{ "graph_line", 0.362f, 0.747f, 0.998f, 1.0f },
				{ "graph_line_2", 0.756f, 0.724f, 0.297f, 1.0f },
				{ "graph_line_3", 0.834f, 0.441f, 0.572f, 1.0f },
				{ "graph_fill", 0.362f, 0.747f, 0.998f, 0.25f },
				{ "graph_grid", 1.0f, 1.0f, 1.0f, 0.06f },
				{ "budget_line", 0.98f, 0.76f, 0.25f, 0.8f },
				{ "accent", 0.73f, 0.52f, 0.98f, 1.0f },
		} },
		// Light.
		{ {
				{ "text", 0.078f, 0.078f, 0.098f, 1.0f },
				{ "text_muted", 0.35f, 0.36f, 0.4f, 1.0f },
				{ "background", 0.961f, 0.961f, 0.969f, 0.98f },
				{ "good", 0.111f, 0.426f, 0.15f, 1.0f },
				{ "warning", 0.56f, 0.36f, 0.0f, 1.0f },
				{ "bad", 0.8f, 0.12f, 0.12f, 1.0f },
				{ "graph_line", 0.183f, 0.547f, 0.766f, 1.0f },
				{ "graph_line_2", 0.558f, 0.527f, 0.113f, 1.0f },
				{ "graph_line_3", 0.608f, 0.269f, 0.389f, 1.0f },
				{ "graph_fill", 0.183f, 0.547f, 0.766f, 0.2f },
				{ "graph_grid", 0.078f, 0.078f, 0.098f, 0.08f },
				{ "budget_line", 0.56f, 0.36f, 0.0f, 0.9f },
				{ "accent", 0.45f, 0.25f, 0.8f, 1.0f },
		} },
		// High contrast.
		{ {
				{ "text", 1.0f, 1.0f, 1.0f, 1.0f },
				{ "text_muted", 0.85f, 0.85f, 0.85f, 1.0f },
				{ "background", 0.0f, 0.0f, 0.0f, 1.0f },
				{ "good", 0.2f, 1.0f, 0.2f, 1.0f },
				{ "warning", 1.0f, 0.8f, 0.0f, 1.0f },
				{ "bad", 1.0f, 0.2f, 0.2f, 1.0f },
				{ "graph_line", 0.292f, 0.723f, 0.992f, 1.0f },
				{ "graph_line_2", 0.946f, 0.789f, 0.332f, 1.0f },
				{ "graph_line_3", 0.977f, 0.526f, 0.569f, 1.0f },
				{ "graph_fill", 0.292f, 0.723f, 0.992f, 0.25f },
				{ "graph_grid", 1.0f, 1.0f, 1.0f, 0.2f },
				{ "budget_line", 1.0f, 0.55f, 0.15f, 1.0f },
				{ "accent", 1.0f, 1.0f, 0.0f, 1.0f },
		} },
} };

/// Each role of a palette, as its index there: what a board reads its colours by, so a role's name has one
/// authority (the palette's entry) and the asserts below hold the two in step.
enum PaletteRole : std::uint8_t {
	ROLE_TEXT,
	ROLE_TEXT_MUTED,
	ROLE_BACKGROUND,
	ROLE_GOOD,
	ROLE_WARNING,
	ROLE_BAD,
	ROLE_GRAPH_LINE,
	ROLE_GRAPH_LINE_2,
	ROLE_GRAPH_LINE_3,
	ROLE_GRAPH_FILL,
	ROLE_GRAPH_GRID,
	ROLE_BUDGET_LINE,
	ROLE_ACCENT,
	ROLE_MAX,
};

static_assert(ROLES == ROLE_MAX);

/// Whether each palette has its roles in the order of `PaletteRole`, which `roles` names.
constexpr bool are_palettes_in_step(const std::array<std::string_view, ROLES> &roles) {
	for (const PaletteTable &palette : PALETTES) {
		for (std::size_t role = 0; role < ROLES; ++role) {
			if (palette[role].role != roles[role]) {
				return false;
			}
		}
	}
	return true;
}
static_assert(are_palettes_in_step({ "text", "text_muted", "background", "good", "warning",
		"bad", "graph_line", "graph_line_2", "graph_line_3", "graph_fill",
		"graph_grid", "budget_line", "accent" }));

inline constexpr PaletteEntry FALLBACK{ "", 1.0f, 0.0f, 1.0f, 1.0f };

/// The entry of `role` in `palette`, or `FALLBACK`.
constexpr const PaletteEntry &colour_of(const PaletteTable &palette, std::string_view role) {
	for (const PaletteEntry &entry : palette) {
		if (entry.role == role) {
			return entry;
		}
	}
	return FALLBACK;
}

} // namespace gubbins
