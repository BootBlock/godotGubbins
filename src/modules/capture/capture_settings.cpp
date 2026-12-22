#include "modules/capture/capture_settings.h"

#include <godot_cpp/classes/global_constants.hpp>

#include "core/project_setting.h"

namespace gubbins {

void declare_capture_settings() {
	declare_setting(CAPTURE_MAX_FRAMES_SETTING, DEFAULT_CAPTURE_MAX_FRAMES, false, godot::PROPERTY_HINT_RANGE,
			"1,1000000,1,or_greater");
	declare_setting(CAPTURE_MAX_SPANS_SETTING, DEFAULT_CAPTURE_MAX_SPANS, false, godot::PROPERTY_HINT_RANGE,
			"1,100000000,1,or_greater");
	declare_setting(CAPTURE_GPU_PASSES_SETTING, DEFAULT_CAPTURE_GPU_PASSES, false);
	declare_setting(HITCHES_SETTING, DEFAULT_HITCHES, false);
	declare_setting(HITCH_FACTOR_SETTING, DEFAULT_HITCH_FACTOR, false, godot::PROPERTY_HINT_RANGE, "1,100,0.1,or_greater");
	declare_setting(HITCH_MIN_MS_SETTING, DEFAULT_HITCH_MIN_MS, false, godot::PROPERTY_HINT_RANGE,
			"0,1000,0.1,or_greater,suffix:ms");
	declare_setting(HITCH_PRE_ROLL_SETTING, DEFAULT_HITCH_PRE_ROLL, false, godot::PROPERTY_HINT_RANGE,
			"0,3600,1,or_greater");
	declare_setting(HITCH_POST_ROLL_SETTING, DEFAULT_HITCH_POST_ROLL, false, godot::PROPERTY_HINT_RANGE,
			"1,3600,1,or_greater");
	declare_setting(HITCH_MAX_SPANS_SETTING, DEFAULT_HITCH_MAX_SPANS, false, godot::PROPERTY_HINT_RANGE,
			"2,10000000,1,or_greater");
	declare_setting(HITCH_KEEP_SETTING, DEFAULT_HITCH_KEEP, false, godot::PROPERTY_HINT_RANGE, "1,1024,1,or_greater");
}

} // namespace gubbins
