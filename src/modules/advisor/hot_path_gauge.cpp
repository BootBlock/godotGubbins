#include "modules/advisor/hot_path_gauge.h"

#include <algorithm>
#include <limits>
#include <string_view>
#include <utility>

#include <godot_cpp/variant/rid.hpp>

namespace gubbins {

namespace {

using advisor::HotFigure;

constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();
/// The figures of the time each step of the frame takes.
constexpr std::string_view PROCESS_TIME = "process.mean";
constexpr std::string_view PHYSICS_TIME = "physics.mean";
constexpr std::string_view SCOPE_PREFIX = "scope.";

constexpr std::array<HotFigure, 1> RANKED{ HotFigure::MS };
constexpr std::array<HotFigure, 6> IN_FULL{ HotFigure::MS, HotFigure::CALLS, HotFigure::UNSEEN, HotFigure::UNCHANGED,
	HotFigure::ELEMENTS, HotFigure::SCALING };

double &figure_of(MeasuredPath &path, HotFigure figure) {
	return path.figures[static_cast<std::size_t>(figure)];
}

double ms_of(const MeasuredPath &path) {
	return path.figures[static_cast<std::size_t>(HotFigure::MS)];
}

} // namespace

void HotPathGauge::start(
		std::vector<HotPathCandidate> candidates, const godot::Ref<GubbinsHost> &host, std::int64_t now_usec) {
	stop();
	host_ = host;
	measured_.clear();
	measured_.reserve(candidates.size());
	for (HotPathCandidate &candidate : candidates) {
		MeasuredPath path;
		path.candidate = std::move(candidate);
		path.figures.fill(NOT_MEASURED);
		measured_.push_back(std::move(path));
	}
	ranking_ = true;
	declare(RANKED);
	window_.open(now_usec, RANK_USEC, RANK_FRAMES);
}

bool HotPathGauge::tick(std::int64_t now_usec) {
	if (!hold_.holding()) {
		return true;
	}
	if (!window_.frame(now_usec)) {
		return false;
	}
	read();
	if (ranking_ && !measured_.empty()) {
		ranking_ = false;
		keep_costliest();
		declare(IN_FULL);
		window_.open(now_usec, MEASURE_USEC, MEASURE_FRAMES);
		return false;
	}
	stop();
	return true;
}

void HotPathGauge::stop() {
	hold_.release();
	hold_.begin();
	declared_.clear();
	ranking_ = false;
}

void HotPathGauge::declare(std::span<const HotFigure> wanted) {
	hold_.begin();
	declared_.clear();
	const auto need = [this](std::string_view id) {
		std::optional<Figure> figure = resolve_figure(id, **host_);
		if (figure.has_value()) {
			hold_.need(*figure, **host_);
		}
		return figure;
	};
	process_time_ = need(PROCESS_TIME);
	physics_time_ = need(PHYSICS_TIME);
	for (std::size_t path = 0; path < measured_.size(); ++path) {
		const std::string scope = std::string(SCOPE_PREFIX) + measured_[path].candidate.name;
		for (const HotFigure kind : wanted) {
			const std::optional<std::string_view> suffix = advisor::scope_figure_suffix(kind);
			std::optional<Figure> figure = suffix.has_value() ? need(scope + std::string(*suffix)) : std::nullopt;
			if (figure.has_value()) {
				declared_.push_back(Declared{ path, kind, std::move(*figure) });
			}
		}
	}
	// No view's render time is read, so there is no viewport to measure.
	hold_.hold(godot::RID());
}

void HotPathGauge::read() {
	const FigureContext context = hold_.context();
	for (const Declared &declared : declared_) {
		figure_of(measured_[declared.path], declared.kind) = read_figure(declared.figure, context);
	}
	const double process_ms = process_time_.has_value() ? read_figure(*process_time_, context) : NOT_MEASURED;
	const double physics_ms = physics_time_.has_value() ? read_figure(*physics_time_, context) : NOT_MEASURED;
	// A step whose time the frames did not show has no share: with nothing drawn (a headless run), no mark of the
	// engine ends the process step, so its time reads 0.
	for (MeasuredPath &path : measured_) {
		// Nor has a path that both steps may run: nothing says which of them its time is in.
		const bool both = path.candidate.in_process_step && path.candidate.in_physics_step;
		const double step_ms = both ? NOT_MEASURED : path.candidate.in_process_step ? process_ms : physics_ms;
		figure_of(path, HotFigure::SHARE_OF_PROCESS) = step_ms > 0.0 ? ms_of(path) / step_ms * 100.0 : NOT_MEASURED;
	}
	// One that took no time, or ran on no thread but a worker's, is no hot path (a time not measured is not above 0).
	std::erase_if(measured_, [](const MeasuredPath &path) { return !(ms_of(path) > 0.0); });
	std::stable_sort(measured_.begin(), measured_.end(),
			[](const MeasuredPath &left, const MeasuredPath &right) { return ms_of(left) > ms_of(right); });
}

void HotPathGauge::keep_costliest() {
	std::size_t process = 0;
	std::size_t physics = 0;
	std::erase_if(measured_, [&process, &physics](const MeasuredPath &path) {
		const bool for_process = path.candidate.in_process_step && process < TOP_PATHS;
		const bool for_physics = path.candidate.in_physics_step && physics < TOP_PATHS;
		process += for_process ? 1 : 0;
		physics += for_physics ? 1 : 0;
		return !for_process && !for_physics;
	});
}

} // namespace gubbins
