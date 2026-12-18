#pragma once

#include <array>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "core/figures/figure_catalogue.h"
#include "core/figures/figure_hold.h"

namespace gubbins {

/// The counters a capture and the hitch recorder keep each frame, read as a board reads them: each resolved once from
/// the figure catalogue by its id, what reading them needs held with them (the census, say) while they are held, and
/// one value a counter written in place each frame, so a read allocates nothing.
class CaptureCounters {
public:
	/// The counters kept, by figure id, in their order.
	static constexpr std::array<std::string_view, 13> IDS{ "nodes_processing", "nodes", "orphan_nodes", "objects",
		"draw_calls", "primitives", "static_memory", "video_memory", "compiles_canvas", "compiles_mesh",
		"compiles_surface", "compiles_draw", "compiles_specialisation" };
	/// The prefix of the pipeline compiles' ids, which a hitch lists first among its counters that changed.
	static constexpr std::string_view COMPILES_PREFIX = "compiles_";

	CaptureCounters() : values_(IDS.size(), std::numeric_limits<double>::quiet_NaN()) {}

	/// Resolves the counters and holds what reading them needs.
	void hold();
	/// Lets go of what it holds.
	void release();

	/// Reads every counter now (NAN for one the catalogue does not resolve) and answers the values, in `IDS`' order.
	std::span<const double> read();

	/// The indexes of the pipeline compiles' counters.
	static std::span<const std::size_t> compiles();

private:
	FigureHold hold_;
	/// Each counter's figure, or none where the catalogue does not resolve it.
	std::vector<std::optional<Figure>> figures_;
	std::vector<double> values_;
};

} // namespace gubbins
