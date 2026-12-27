#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <godot_cpp/classes/ref.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/figures/figure_hold.h"
#include "core/gubbins_host.h"
#include "modules/advisor/logic/hot_path_metrics.h"
#include "modules/advisor/logic/measuring_window.h"
#include "modules/diagnose/gubbins_diagnosis.h"

namespace gubbins {

/// A cost scope that may be a hot path: its name, and which steps of the frame can run it.
struct HotPathCandidate {
	std::string name;
	bool in_process_step = true;
	bool in_physics_step = true;
};

/// A candidate measured: each figure by `advisor::HotFigure`, NAN where it is not measured.
struct MeasuredPath {
	HotPathCandidate candidate;
	std::array<double, advisor::HOT_FIGURE_COUNT> figures{};
};

/// Measures cost scopes for one window, then lets go: first the own time of every candidate, to find the costliest of
/// each step, then every figure of those alone, since what a call notes of its objects is worked out only for a scope
/// whose note figures someone reads. A scope's own time is what it takes on the main thread, less the scopes nested in
/// it, so neither a scope around others nor a worker's is taken for the hot path. The figures are the catalogue's, held
/// as any reader's are (`FigureHold`), so nothing records once it has stopped.
class HotPathGauge {
public:
	/// The candidates of each step that are measured in full.
	static constexpr std::size_t TOP_PATHS = 3;
	/// How long it ranks the candidates, and how long it measures the costliest: one window of 5 seconds together.
	static constexpr std::int64_t RANK_USEC = GubbinsDiagnosis::INTERVAL_USEC;
	static constexpr std::int64_t MEASURE_USEC = 4 * GubbinsDiagnosis::INTERVAL_USEC;
	/// The least frames each part takes, however long they are: a stall as long as the ranking would leave it no frame
	/// to read, and every scope would seem never to have run. A game at 10 frames a second or faster takes no longer.
	static constexpr std::int32_t RANK_FRAMES = 10;
	static constexpr std::int32_t MEASURE_FRAMES = 20;

	/// Starts measuring `candidates` at `now_usec`; their labels and budgets are `host`'s.
	void start(std::vector<HotPathCandidate> candidates, const godot::Ref<GubbinsHost> &host, std::int64_t now_usec);
	/// Goes on measuring, called once a frame; true once it is done, with everything let go and `measured` filled.
	bool tick(std::int64_t now_usec);
	/// Lets go at once.
	void stop();

	/// The costliest candidates, costliest first, once it is done: none that never ran on the main thread.
	std::span<const MeasuredPath> measured() const { return measured_; }

private:
	/// Declares the figures `wanted` of every path it measures, with each step's time, and holds them.
	void declare(std::span<const advisor::HotFigure> wanted);
	/// Reads every declared figure into the paths, and sorts them, costliest first; those that never ran on the main
	/// thread go.
	void read();
	/// Keeps the costliest paths of each step.
	void keep_costliest();

	struct Declared {
		std::size_t path = 0;
		advisor::HotFigure kind = advisor::HotFigure::MS;
		Figure figure;
	};

	godot::Ref<GubbinsHost> host_;
	FigureHold hold_;
	std::vector<Declared> declared_;
	std::optional<Figure> process_time_;
	std::optional<Figure> physics_time_;
	std::vector<MeasuredPath> measured_;
	advisor::MeasuringWindow window_;
	bool ranking_ = false;
};

} // namespace gubbins
