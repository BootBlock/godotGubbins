#pragma once

#include <array>
#include <cstdint>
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
///
/// `text` and `background` are #EBEDF2 and #12141A; the background is all but opaque (0.97), so the scene never shows
/// through text. A value is drawn in `text`, and in `warning` or `bad` only past its budget's warning share or its
/// budget; `good` is for what is good news in itself. `accent` marks interaction alone (the selected tab, focus), and
/// `budget_line` is the only coloured reference line of a graph; its grid is faint.
inline constexpr std::array<PaletteEntry, 13> DEFAULT_PALETTE{ {
		{ "text", 0.922f, 0.929f, 0.949f, 1.0f },
		{ "text_muted", 0.62f, 0.65f, 0.70f, 1.0f },
		{ "background", 0.071f, 0.078f, 0.102f, 0.97f },
		{ "good", 0.38f, 0.85f, 0.47f, 1.0f },
		{ "warning", 0.98f, 0.76f, 0.25f, 1.0f },
		{ "bad", 0.96f, 0.33f, 0.31f, 1.0f },
		{ "graph_line", 0.40f, 0.74f, 0.98f, 1.0f },
		{ "graph_line_2", 0.38f, 0.85f, 0.47f, 1.0f },
		{ "graph_line_3", 0.96f, 0.55f, 0.31f, 1.0f },
		{ "graph_fill", 0.40f, 0.74f, 0.98f, 0.25f },
		{ "graph_grid", 1.0f, 1.0f, 1.0f, 0.06f },
		{ "budget_line", 0.98f, 0.76f, 0.25f, 0.8f },
		{ "accent", 0.73f, 0.52f, 0.98f, 1.0f },
} };

/// Each role of `DEFAULT_PALETTE`, as its index there: what a board reads its colours by, so a role's name has one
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

static_assert(DEFAULT_PALETTE.size() == ROLE_MAX);
static_assert(DEFAULT_PALETTE[ROLE_TEXT].role == "text");
static_assert(DEFAULT_PALETTE[ROLE_TEXT_MUTED].role == "text_muted");
static_assert(DEFAULT_PALETTE[ROLE_BACKGROUND].role == "background");
static_assert(DEFAULT_PALETTE[ROLE_GOOD].role == "good");
static_assert(DEFAULT_PALETTE[ROLE_WARNING].role == "warning");
static_assert(DEFAULT_PALETTE[ROLE_BAD].role == "bad");
static_assert(DEFAULT_PALETTE[ROLE_GRAPH_LINE].role == "graph_line");
static_assert(DEFAULT_PALETTE[ROLE_GRAPH_LINE_2].role == "graph_line_2");
static_assert(DEFAULT_PALETTE[ROLE_GRAPH_LINE_3].role == "graph_line_3");
static_assert(DEFAULT_PALETTE[ROLE_GRAPH_FILL].role == "graph_fill");
static_assert(DEFAULT_PALETTE[ROLE_GRAPH_GRID].role == "graph_grid");
static_assert(DEFAULT_PALETTE[ROLE_BUDGET_LINE].role == "budget_line");
static_assert(DEFAULT_PALETTE[ROLE_ACCENT].role == "accent");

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
