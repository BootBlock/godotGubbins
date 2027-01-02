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
inline constexpr std::size_t ROLES = 15;
using PaletteTable = std::array<PaletteEntry, ROLES>;

/// The suite's palettes, dark, light and high contrast, by `GubbinsHost::ColourScheme`. They are the suite's own, and a
/// game chooses one of them. A role that is not listed reads `FALLBACK`, a magenta that no palette uses, so a missing
/// role is seen at once.
///
/// In the dark one `text` and `background` are #EBEDF2 and #12141A; the background is all but opaque (0.97), so the scene
/// never shows through text. A value is drawn in `text`, and in `warning` or `bad` only past its budget's warning share
/// or its budget; `good` is for what is good news in itself. `accent` marks interaction alone (the selected tab, focus),
/// and `budget_line` is the reference line of a graph; its grid is faint. `mean` and `worst` are for the words of these two
/// values of one figure, and for their lines: no state has them, so a word never looks like a warning.
inline constexpr std::array<PaletteTable, 3> PALETTES{ {
		// Dark.
		{ {
				{ "text", 0.93f, 0.943f, 0.957f, 1.0f },
				{ "text_muted", 0.631f, 0.668f, 0.708f, 1.0f },
				{ "background", 0.055f, 0.075f, 0.097f, 0.97f },
				{ "good", 0.388f, 0.822f, 0.562f, 1.0f },
				{ "warning", 0.976f, 0.733f, 0.317f, 1.0f },
				{ "bad", 0.982f, 0.409f, 0.388f, 1.0f },
				{ "graph_line", 0.395f, 0.654f, 0.981f, 1.0f },
				{ "graph_line_2", 0.68f, 0.668f, 0.18f, 1.0f },
				{ "graph_line_3", 0.908f, 0.489f, 0.663f, 1.0f },
				{ "graph_fill", 0.93f, 0.943f, 0.957f, 0.05f },
				{ "graph_grid", 0.93f, 0.943f, 0.957f, 0.07f },
				{ "budget_line", 0.757f, 0.799f, 0.845f, 0.75f },
				{ "accent", 0.353f, 0.833f, 0.795f, 1.0f },
				{ "mean", 0.891f, 0.757f, 0.995f, 1.0f },
				{ "worst", 0.896f, 0.627f, 0.402f, 1.0f },
		} },
		// Light.
		{ {
				{ "text", 0.094f, 0.126f, 0.159f, 1.0f },
				{ "text_muted", 0.321f, 0.361f, 0.404f, 1.0f },
				{ "background", 0.939f, 0.952f, 0.966f, 0.98f },
				{ "good", 0.013f, 0.453f, 0.254f, 1.0f },
				{ "warning", 0.554f, 0.348f, 0.005f, 1.0f },
				{ "bad", 0.745f, 0.138f, 0.138f, 1.0f },
				{ "graph_line", 0.285f, 0.418f, 0.728f, 1.0f },
				{ "graph_line_2", 0.47f, 0.43f, 0.018f, 1.0f },
				{ "graph_line_3", 0.62f, 0.213f, 0.436f, 1.0f },
				{ "graph_fill", 0.094f, 0.126f, 0.159f, 0.05f },
				{ "graph_grid", 0.094f, 0.126f, 0.159f, 0.09f },
				{ "budget_line", 0.254f, 0.308f, 0.365f, 0.8f },
				{ "accent", 0.0f, 0.474f, 0.464f, 1.0f },
				{ "mean", 0.437f, 0.014f, 0.624f, 1.0f },
				{ "worst", 0.486f, 0.208f, 0.055f, 1.0f },
		} },
		// High contrast.
		{ {
				{ "text", 1.0f, 1.0f, 1.0f, 1.0f },
				{ "text_muted", 0.839f, 0.86f, 0.883f, 1.0f },
				{ "background", 0.0f, 0.0f, 0.0f, 1.0f },
				{ "good", 0.274f, 0.952f, 0.454f, 1.0f },
				{ "warning", 0.999f, 0.805f, 0.271f, 1.0f },
				{ "bad", 0.984f, 0.46f, 0.433f, 1.0f },
				{ "graph_line", 0.414f, 0.737f, 1.0f, 1.0f },
				{ "graph_line_2", 0.886f, 0.852f, 0.387f, 1.0f },
				{ "graph_line_3", 0.994f, 0.549f, 0.659f, 1.0f },
				{ "graph_fill", 1.0f, 1.0f, 1.0f, 0.12f },
				{ "graph_grid", 1.0f, 1.0f, 1.0f, 0.25f },
				{ "budget_line", 1.0f, 1.0f, 1.0f, 1.0f },
				{ "accent", 0.26f, 0.96f, 0.912f, 1.0f },
				{ "mean", 0.579f, 0.468f, 0.989f, 1.0f },
				{ "worst", 0.758f, 0.476f, 0.142f, 1.0f },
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
	ROLE_MEAN,
	ROLE_WORST,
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
		"graph_grid", "budget_line", "accent", "mean", "worst" }));

/// The most curves that one graph stacks.
inline constexpr std::size_t GRAPH_SERIES = 3;

/// The role that colours the curve at `series` of a graph, from the bottom, and each word that names that curve.
constexpr PaletteRole role_of_series(std::size_t series) {
	return static_cast<PaletteRole>(ROLE_GRAPH_LINE + series);
}
static_assert(role_of_series(GRAPH_SERIES - 1) == ROLE_GRAPH_LINE_3);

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
