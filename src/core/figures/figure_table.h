#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include <godot_cpp/variant/string.hpp>

#include "core/logic/value_format.h"

namespace gubbins {

/// What a table figure shows (`FigureKind::TABLE`), as its family's feed keeps it: a column of names, columns of values,
/// the rows in the order they are shown, and a note under them. The feed writes it in place as it samples, so a table
/// that holds still allocates nothing.
struct FigureTable {
	/// The most columns of values.
	static constexpr std::size_t MAX_COLUMNS = 4;

	/// A column of values: its heading in the player's language, and how its values are written.
	struct Column {
		godot::String heading;
		logic::ValueUnit unit = logic::ValueUnit::NONE;
		std::int32_t precision = 0;
	};

	struct Row {
		godot::String name;
		/// One a column; NAN for one that is not known.
		std::array<double, MAX_COLUMNS> values{};
	};

	/// The heading over the names.
	godot::String name_heading;
	std::vector<Column> columns;
	std::vector<Row> rows;
	/// Why it has no rows, or what its reader does not see in them; empty for nothing to say.
	godot::String note;
};

} // namespace gubbins
