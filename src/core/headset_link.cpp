#include "core/headset_link.h"

namespace gubbins {

namespace {

HeadsetLink *registered = nullptr;

} // namespace

void set_headset_link(HeadsetLink *link) {
	registered = link;
	logic::set_headset_state(link);
}

HeadsetLink *headset_link() {
	return registered;
}

} // namespace gubbins
