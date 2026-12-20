#include "core/motion.h"

#include "core/gubbins_host.h"

namespace gubbins::motion {

namespace {

/// Far past the end of any eased change, so one step runs a tween to its end.
constexpr double PAST_THE_END = 3600.0;

} // namespace

double seconds(Kind kind, Channel channel) {
	const Spec &eased = spec(kind);
	if (!GubbinsHost::get_installed()->is_motion_reduced()) {
		return eased.seconds;
	}
	return channel == Channel::FADE ? eased.reduced_fade_seconds : 0.0;
}

godot::Ref<godot::Tween> start(godot::Node &owner, godot::Ref<godot::Tween> &held, Kind kind, Channel channel) {
	stop(held);
	const double time = seconds(kind, channel);
	if (time <= 0.0 || !owner.is_inside_tree()) {
		return {};
	}
	held = owner.create_tween();
	held->set_ease(godot::Tween::EASE_OUT);
	held->set_trans(spec(kind).transition);
	return held;
}

void stop(godot::Ref<godot::Tween> &held) {
	if (held.is_valid()) {
		held->kill();
		held.unref();
	}
}

void finish(godot::Ref<godot::Tween> &held) {
	if (held.is_valid() && held->is_valid()) {
		held->custom_step(PAST_THE_END);
	}
	stop(held);
}

} // namespace gubbins::motion
