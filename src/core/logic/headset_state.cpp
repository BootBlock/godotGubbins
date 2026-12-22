#include "core/logic/headset_state.h"

namespace gubbins::logic {

namespace {

const HeadsetState *registered = nullptr;

} // namespace

void set_headset_state(const HeadsetState *state) {
	registered = state;
}

double headset_interval_ms() {
	return registered != nullptr ? registered->interval_ms() : 0.0;
}

bool headset_unused() {
	return registered != nullptr && registered->out_of_focus();
}

} // namespace gubbins::logic
