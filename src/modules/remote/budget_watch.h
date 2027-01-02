#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <godot_cpp/core/object_id.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/logic/pace.h"
#include "modules/remote/budget_choice.h"
#include "modules/remote/logic/budget_run.h"
#include "modules/remote/logic/watch_episode.h"
#include "modules/remote/logic/watch_plan.h"
#include "modules/remote/logic/watch_texts.h"

namespace gubbins {
class GubbinsHost;
} // namespace gubbins

namespace gubbins::remote {

/// Judges the figures of a watch against the budgets of the project (`GubbinsHost::budget`), which stay the only list of them.
/// The main thread's.
class BudgetWatch {
public:
	/// For a plan that `choose_budgets` made, with its columns.
	BudgetWatch(const WatchPlan &plan, std::span<const WatchColumn> columns);
	~BudgetWatch();
	BudgetWatch(const BudgetWatch &) = delete;
	BudgetWatch &operator=(const BudgetWatch &) = delete;

	/// Judges one row of the columns. Gives the numbers of the new events, until the next call.
	std::span<const std::int64_t> judge(std::span<const double> row, std::int64_t now_usec, std::uint32_t watch, WatchEvents &events);
	BudgetsTold told() const;

	/// The figures that got a budget since the watch began, for a watch on all of them. Each comes back with `add`.
	const std::vector<std::string> &missing() const { return missing_; }
	/// The watch had no room for the last `left_out` of them.
	void forget_missing(std::size_t left_out) {
		missing_.clear();
		left_out_ += left_out;
	}
	/// Judges the figure `id` too, which is in `column`. After the last one, call `find_frame_figures`.
	void add(std::size_t column, const std::string &id);
	/// Whether the figure `id` is judged with `FRAME_FIGURES`.
	static bool needs_frame_figures_for(const std::string &id);
	/// Finds `FRAME_FIGURES` among `columns`, which has all of them or needs none.
	void find_frame_figures(std::span<const WatchColumn> columns);

private:
	struct Judged {
		std::size_t column = 0;
		std::string id;
		Figure figure;
		BudgetKind kind = BudgetKind::PLAIN;
		FigureNeed need = FigureNeed::NOTHING;
		WatchEpisode episode;
	};
	/// Why figures are not judged now.
	struct Reasons {
		std::optional<NotJudged> all;
		std::optional<NotJudged> renderer;
		std::optional<NotJudged> picture;

		const std::optional<NotJudged> &of(FigureNeed need) const {
			return all.has_value() || need == FigureNeed::NOTHING ? all : need == FigureNeed::RENDERER ? renderer : picture;
		}
	};

	/// Hears of the changes of `host`, and no longer of those of the last one.
	void listen_to(godot::ObjectID host);
	/// Reads the budgets again where the host, its budgets or the figures of the game changed.
	void read_budgets(const GubbinsHost &host, WatchEvents &events);
	double budget_of(const Judged &judged, const GubbinsHost &host, const godot::StringName &tier) const;
	void read_pace(const GubbinsHost &host, std::int64_t now_usec);
	static Reasons reasons_of(const GubbinsHost &host);
	/// Gives one row of the figure `index` to its judge, and tells `events`. The number of a new event, or 0.
	std::int64_t note(std::size_t index, const BudgetRow &row, std::int64_t now_usec, std::uint32_t watch, WatchEvents &events);

	/// The agent named no figure.
	bool is_all_ = false;
	std::vector<Judged> figures_;
	BudgetRun run_;
	/// The columns of `FRAME_FIGURES`, or nothing where no figure needs them.
	std::optional<std::array<std::size_t, FRAME_FIGURES.size()>> frame_columns_;
	logic::Pace pace_;
	std::int64_t pace_read_usec_ = 0;
	godot::ObjectID host_id_;
	std::uint64_t revision_ = 0;
	/// Of the figures that there are, which a game can add to as it runs.
	std::int64_t catalogue_revision_ = 0;
	std::vector<std::int64_t> begun_;
	std::vector<std::string> missing_;
	std::size_t left_out_ = 0;
};

} // namespace gubbins::remote
