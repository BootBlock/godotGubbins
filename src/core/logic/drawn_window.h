#pragma once

#include <cstdint>
#include <optional>

namespace gubbins::logic {

/// Why the engine draws no frame.
enum class Undrawn : std::uint8_t {
	NO_WINDOW,
	MINIMISED,
};

/// Whether the engine drew during the time of one row of figures. It is asked only at the two ends of that time, so a pause
/// that is shorter than a row can stay unseen.
class DrawnWindow {
public:
	void start(std::optional<Undrawn> now) { began_ = now; }

	/// Ends the time of a row and starts that of the next one. A row that began without a picture stays without one, because
	/// its means have frames that were not drawn, and its counts can be of an old frame.
	void next(std::optional<Undrawn> now) {
		why_ = now.has_value() ? now : began_;
		began_ = now;
	}

	/// Why the last row is not one of drawn frames only.
	std::optional<Undrawn> why() const { return why_; }

private:
	std::optional<Undrawn> began_;
	std::optional<Undrawn> why_;
};

} // namespace gubbins::logic
