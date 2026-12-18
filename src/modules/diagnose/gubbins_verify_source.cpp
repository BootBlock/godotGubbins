#include "modules/diagnose/gubbins_verify_source.h"

namespace gubbins {

godot::Ref<GubbinsVerifySource> GubbinsVerifySource::installed_;

void GubbinsVerifySource::install(const godot::Ref<GubbinsVerifySource> &source) {
	installed_ = source;
}

} // namespace gubbins
