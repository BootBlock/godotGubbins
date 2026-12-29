#include "modules/remote/logic/pad.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

#include "core/logic/letters.h"

namespace gubbins::remote {

namespace {

using Kind = PadPart::Kind;

/// The numbers are those of JoyButton and JoyAxis.
constexpr PadPart PARTS[] = {
	{ Kind::BUTTON, 0, "A" },
	{ Kind::BUTTON, 1, "B" },
	{ Kind::BUTTON, 2, "X" },
	{ Kind::BUTTON, 3, "Y" },
	{ Kind::BUTTON, 9, "LB" },
	{ Kind::BUTTON, 10, "RB" },
	{ Kind::TRIGGER, 4, "LT" },
	{ Kind::TRIGGER, 5, "RT" },
	{ Kind::BUTTON, 7, "LS" },
	{ Kind::BUTTON, 8, "RS" },
	{ Kind::BUTTON, 4, "Back" },
	{ Kind::BUTTON, 6, "Start" },
	{ Kind::BUTTON, 5, "Guide" },
	{ Kind::BUTTON, 11, "Up" },
	{ Kind::BUTTON, 12, "Down" },
	{ Kind::BUTTON, 13, "Left" },
	{ Kind::BUTTON, 14, "Right" },
	{ Kind::STICK, 0, "left stick" },
	{ Kind::STICK, 2, "right stick" },
};

} // namespace

std::optional<PadPart> pad_part(std::string_view name) {
	const auto is_same = [](char one, char other) { return logic::fold(one) == logic::fold(other); };
	const auto *const found = std::find_if(std::begin(PARTS), std::end(PARTS), [&](const PadPart &part) { return std::equal(part.name.begin(), part.name.end(), name.begin(), name.end(), is_same); });
	return found == std::end(PARTS) ? std::nullopt : std::optional(*found);
}

std::string pad_names() {
	std::string names;
	for (const PadPart &part : PARTS) {
		names += (names.empty() ? "" : ", ") + std::string(part.name);
	}
	return names;
}

} // namespace gubbins::remote
