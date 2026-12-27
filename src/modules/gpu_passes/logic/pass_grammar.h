#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace gubbins::gpu_passes {

/// What a timestamp's name says it marks.
enum class MarkKind : std::uint8_t {
	/// The start of a pass that ends at the next point: how the renderer marks its own passes.
	POINT,
	/// The start and the end of a pass that names both.
	BEGIN,
	END,
	/// The start and the end of a group of the renderer's points.
	GROUP_OPEN,
	GROUP_CLOSE,
	/// The edge of a viewport's own measure, which is no pass: it only ends the point before it.
	EDGE,
};

/// A timestamp's name, read: its kind, and the levels of its pass from the outermost to the pass itself (none for an
/// edge). The levels point into the name.
struct MarkName {
	MarkKind kind = MarkKind::EDGE;
	std::vector<std::string_view> levels;
};

/// How a pair of timestamps names its pass: `<level><separator><level>...<begin or end>`, with a prefix that counts for
/// nothing where the name starts with it. The renderer's own points are read the one way the engine writes them.
struct PassGrammar {
	std::string begin = "|begin";
	std::string end = "|end";
	/// Each character that parts two levels.
	std::string separators = "|/";
	/// Left out of a pair's levels where the name starts with it; empty leaves nothing out.
	std::string prefix;

	/// Reads `name`. A name that fits no pair is a point, kept as it is written.
	MarkName read(std::string_view name) const;
};

} // namespace gubbins::gpu_passes
