#include "modules/benchmark/benchmark_settings.h"

#include "core/project_setting.h"

namespace gubbins {

void declare_benchmark_settings() {
	declare_setting(BASELINES_SETTING, DEFAULT_BASELINES, false, godot::PROPERTY_HINT_DIR);
}

} // namespace gubbins
