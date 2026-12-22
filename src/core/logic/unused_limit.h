#pragma once

#include <cstdint>

namespace gubbins::logic {

/// How long a run waits for a headset that nobody uses. Such a run takes no frame meanwhile, so one whose headset stays
/// off the head would never end, nor would a script that awaits it. Taking the headset off for a moment ends nothing.
class UnusedLimit {
public:
	static constexpr std::int64_t LIMIT_USEC = 60'000'000;

	/// Takes one frame drawn at `usec`, `measured` or drawn while the headset is not in use. Returns whether every frame
	/// for `LIMIT_USEC` was drawn without it.
	bool reached(bool measured, std::int64_t usec) {
		if (measured) {
			since_usec_ = NEVER;
			return false;
		}
		if (since_usec_ == NEVER) {
			since_usec_ = usec;
		}
		return usec - since_usec_ >= LIMIT_USEC;
	}

private:
	static constexpr std::int64_t NEVER = -1;

	std::int64_t since_usec_ = NEVER;
};

} // namespace gubbins::logic
