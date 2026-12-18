#include "modules/capture/capture_settings.h"

#include <godot_cpp/classes/global_constants.hpp>

#include "core/project_setting.h"

namespace gubbins {

void declare_capture_settings() {
	declare_setting(CAPTURE_MAX_FRAMES_SETTING, DEFAULT_CAPTURE_MAX_FRAMES, false, godot::PROPERTY_HINT_RANGE,
			"1,1000000,1,or_greater");
	declare_setting(CAPTURE_MAX_SPANS_SETTING, DEFAULT_CAPTURE_MAX_SPANS, false, godot::PROPERTY_HINT_RANGE,
			"1,100000000,1,or_greater");
}

} // namespace gubbins
