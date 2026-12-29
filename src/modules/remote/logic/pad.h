#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace gubbins::remote {

/// A button, a stick or a trigger of a gamepad.
struct PadPart {
	enum class Kind : std::uint8_t { BUTTON, STICK, TRIGGER };
	Kind kind = Kind::BUTTON;
	/// The engine's number of the button or of the axis. A stick has the next axis too.
	int number = 0;
	/// As it is printed on an Xbox gamepad.
	std::string_view name;
};

/// The part with this name. The case of its letters does not matter.
std::optional<PadPart> pad_part(std::string_view name);

/// All names, for the answer to a wrong one.
std::string pad_names();

} // namespace gubbins::remote
