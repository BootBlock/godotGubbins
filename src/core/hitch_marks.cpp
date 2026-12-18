#include "core/hitch_marks.h"

namespace gubbins {

namespace {

HitchMarks *registered = nullptr;

} // namespace

void set_hitch_marks(HitchMarks *marks) {
	registered = marks;
}

HitchMarks *hitch_marks() {
	return registered;
}

} // namespace gubbins
