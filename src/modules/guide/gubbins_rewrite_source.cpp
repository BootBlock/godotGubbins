#include "modules/guide/gubbins_rewrite_source.h"

#include <godot_cpp/core/class_db.hpp>

namespace gubbins {

namespace {

const char *const SIGNAL_ADVICE_CHANGED = "advice_changed";

} // namespace

godot::Ref<GubbinsRewriteSource> GubbinsRewriteSource::installed_;

void GubbinsRewriteSource::_bind_methods() {
	ADD_SIGNAL(godot::MethodInfo(SIGNAL_ADVICE_CHANGED,
			godot::PropertyInfo(
					godot::Variant::OBJECT, "finding", godot::PROPERTY_HINT_RESOURCE_TYPE, "GubbinsFinding")));
}

void GubbinsRewriteSource::install(const godot::Ref<GubbinsRewriteSource> &source) {
	installed_ = source;
}

void GubbinsRewriteSource::announce_changed(const godot::Ref<GubbinsFinding> &finding) {
	emit_signal(SIGNAL_ADVICE_CHANGED, finding);
}

} // namespace gubbins
