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
#include "modules/remote/logic/budget_run.h"
#include "modules/remote/logic/watch_episode.h"
#include "modules/remote/logic/watch_plan.h"

namespace gubbins {
class GubbinsHost;
} // namespace gubbins

namespace gubbins::remote {

/// Judges the figures of a watch against the budgets of the project (`GubbinsHost::budget`), which stay the only list of them.
/// The main thread's.
class BudgetWatch {
public:
	static constexpr std::size_t MOST_FIGURES = 32;

	/// Puts the figures that have a budget into the columns of `plan`, or only those that it names, and after them what judging
	/// them needs. Each budget has one figure. Answers the reason where there is none.
	static std::string choose(WatchPlan &plan);

	/// For a plan that `choose` made.
	explicit BudgetWatch(const WatchPlan &plan);
	~BudgetWatch();
	BudgetWatch(const BudgetWatch &) = delete;
	BudgetWatch &operator=(const BudgetWatch &) = delete;

	/// Judges one row of the columns. Gives the numbers of the new events, until the next call.
	std::span<const std::int64_t> judge(std::span<const double> row, std::int64_t now_usec, std::uint32_t watch, WatchEvents &events);
	BudgetsTold told() const { return run_.told(); }

private:
	struct Judged {
		std::size_t column = 0;
		godot::StringName budget;
		BudgetKind kind = BudgetKind::PLAIN;
		bool higher_is_worse = true;
		/// Without a drawn frame, its value says nothing.
		bool needs_picture = false;
		WatchEpisode episode;
	};
	/// What the row of each figure has in place of its value, where it is not judged.
	struct Reasons {
		std::optional<NotJudged> all;
		std::optional<NotJudged> picture;
	};

	/// Hears of the changes of `host`, and no longer of those of the last one.
	void listen_to(godot::ObjectID host);
	/// Reads the budgets again where the host or its budgets changed. `on_lost` gets each figure whose open break ends so.
	template <typename OnLost>
	void read_budgets(const GubbinsHost &host, const OnLost &on_lost);
	void read_pace(const GubbinsHost &host, std::int64_t now_usec);
	static Reasons reasons_of(const GubbinsHost &host);

	std::vector<Judged> figures_;
	BudgetRun run_;
	/// The columns of the mean frame, its work, its physics and its process step.
	std::array<std::size_t, 4> frame_columns_{};
	logic::Pace pace_;
	std::int64_t pace_read_usec_ = 0;
	godot::ObjectID host_id_;
	std::uint64_t revision_ = 0;
	std::vector<std::int64_t> begun_;
};

} // namespace gubbins::remote
