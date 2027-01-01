#include "modules/remote/other_load.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <godot_cpp/classes/time.hpp>

#include "core/gubbins_host.h"

namespace gubbins::remote {

namespace {

#ifdef _WIN32
constexpr bool IS_COUNTED = true;
#else
constexpr bool IS_COUNTED = false;
#endif
/// The first value comes after one to two seconds, later on a busy computer.
constexpr std::int64_t MOST_WAIT_USEC = 4'000'000;

std::int64_t now_usec() {
	return static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec());
}

} // namespace

void OtherLoad::begin() {
	sum_ = 0.0;
	time_usec_ = 0.0;
	most_ = 0.0;
	begun_usec_ = now_usec();
	last_usec_ = begun_usec_;
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	// No other system says which program uses the graphics card.
	figure_ = IS_COUNTED ? resolve_figure("counter.gpu_load_others", *host.ptr()) : std::nullopt;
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
	const std::int64_t now = now_usec();
	const auto passed_usec = static_cast<double>(now - std::exchange(last_usec_, now));
	for (const std::unique_ptr<FigureFeed> &feed : hold_.feeds()) {
		feed->sample(now, context, *GubbinsHost::get_installed().ptr());
	}
	const double percent = read_figure(*figure_, context);
	if (std::isnan(percent)) {
		return;
	}
	// By time, not by frame: a second in which another program slows the game has fewer frames.
	sum_ += percent * passed_usec;
	time_usec_ += passed_usec;
	most_ = std::max(most_, percent);
}

bool OtherLoad::is_ready() const {
	return !figure_.has_value() || time_usec_ > 0.0 || now_usec() - begun_usec_ > MOST_WAIT_USEC;
}

std::optional<CardLoad> OtherLoad::end() {
	hold_.release();
	// The experiment lives as long as the program, so this keeps no object of the engine.
	hold_.set_probes({});
	figure_.reset();
	return time_usec_ > 0.0 ? std::optional(CardLoad{ sum_ / time_usec_, most_ }) : std::nullopt;
}

} // namespace gubbins::remote
