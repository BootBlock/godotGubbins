#include "modules/remote/other_load.h"

#include <algorithm>
#include <cmath>

#include <godot_cpp/classes/time.hpp>

#include "core/gubbins_host.h"

namespace gubbins::remote {

void OtherLoad::begin() {
	sum_ = 0.0;
	most_ = 0.0;
	frames_ = 0;
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	figure_ = resolve_figure("counter.gpu_load_others", *host.ptr());
	if (figure_.has_value()) {
		hold_.begin();
		hold_.need(*figure_, *host.ptr());
		hold_.hold({});
	}
}

void OtherLoad::sample() {
	if (!figure_.has_value()) {
		return;
	}
	const FigureContext context = hold_.context();
	const auto now_usec = static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec());
	for (const std::unique_ptr<FigureFeed> &feed : hold_.feeds()) {
		feed->sample(now_usec, context, *GubbinsHost::get_installed().ptr());
	}
	const double percent = read_figure(*figure_, context);
	if (std::isnan(percent)) {
		return;
	}
	sum_ += percent;
	most_ = std::max(most_, percent);
	++frames_;
}

std::optional<CardLoad> OtherLoad::end() {
	hold_.release();
	figure_.reset();
	return frames_ > 0 ? std::optional(CardLoad{ sum_ / static_cast<double>(frames_), most_ }) : std::nullopt;
}

} // namespace gubbins::remote
