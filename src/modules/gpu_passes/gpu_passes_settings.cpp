#include "modules/gpu_passes/gpu_passes_settings.h"

#include "core/project_setting.h"
#include "core/text.h"

namespace gubbins {

namespace {

std::string text_setting(const char *name, const std::string &fallback) {
	return utf8_of(read_setting<godot::String>(name, string_of(fallback)));
}

} // namespace

void declare_gpu_passes_settings() {
	const gpu_passes::PassGrammar initial;
	declare_setting(GPU_PASSES_BEGIN_SETTING, string_of(initial.begin), false);
	declare_setting(GPU_PASSES_END_SETTING, string_of(initial.end), false);
	declare_setting(GPU_PASSES_SEPARATORS_SETTING, string_of(initial.separators), false);
	declare_setting(GPU_PASSES_PREFIX_SETTING, string_of(initial.prefix), false);
}

gpu_passes::PassGrammar grammar_in_force() {
	const gpu_passes::PassGrammar initial;
	gpu_passes::PassGrammar grammar;
	grammar.begin = text_setting(GPU_PASSES_BEGIN_SETTING, initial.begin);
	grammar.end = text_setting(GPU_PASSES_END_SETTING, initial.end);
	grammar.separators = text_setting(GPU_PASSES_SEPARATORS_SETTING, initial.separators);
	grammar.prefix = text_setting(GPU_PASSES_PREFIX_SETTING, initial.prefix);
	return grammar;
}

} // namespace gubbins
