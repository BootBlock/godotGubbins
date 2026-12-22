#include "core/baseline_list.h"

namespace gubbins {

namespace {

ReadBaselines registered = nullptr;

} // namespace

void set_baseline_reader(ReadBaselines reader) {
	registered = reader;
}

ReadBaselines baseline_reader() {
	return registered;
}

} // namespace gubbins
