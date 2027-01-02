#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/figures/figure_catalogue.h"
#include "modules/remote/logic/budget_row.h"
#include "modules/remote/logic/watch_plan.h"

namespace gubbins {
class GubbinsHost;
} // namespace gubbins

namespace gubbins::remote {

/// What must be there, or the value of a figure says nothing.
enum class FigureNeed : std::uint8_t {
	NOTHING,
	RENDERER, ///< Without one, as in a game without a window, the engine gives 0.
	PICTURE, ///< Without a drawn frame, it is of none or of an old one.
};

/// The figures that judging a part of the frame needs: the mean frame, its work, its physics and its process step.
inline constexpr std::array<const char *, 4> FRAME_FIGURES{ "frame.mean", "work.mean", "physics.mean", "process.mean" };

BudgetKind budget_kind_of(const Figure &figure);
/// Whether judging `figure` needs `FRAME_FIGURES`. They are read for nothing else.
inline bool needs_frame_figures(const Figure &figure) {
	return budget_kind_of(figure) != BudgetKind::PLAIN;
}
FigureNeed need_of(const Figure &figure);
/// The same, without the times of the frame: those of a game without a window are true, and only a budget is not for them.
FigureNeed need_to_read(const Figure &figure);
/// Why the figures that need the renderer, or a picture, say nothing now.
struct NoPicture {
	std::optional<NotJudged> renderer;
	std::optional<NotJudged> picture;

	const std::optional<NotJudged> &of(FigureNeed need) const {
		static constexpr std::optional<NotJudged> NO_REASON;
		return need == FigureNeed::NOTHING ? NO_REASON : need == FigureNeed::RENDERER ? renderer : picture;
	}
};
/// It asks the window only where `needs_picture`.
NoPicture why_no_picture(bool needs_picture);
/// How long the budget must be broken until that is told: longer where one reading stands for a long time.
std::int64_t sustain_of(const Figure &figure);

/// The figures with a budget in force, for a watch that names none: one for each budget, and each row of the game's own
/// sources. Without the frames a second where the time of the frame has a budget, because both are one fact.
std::vector<std::string> budgeted_figures(const GubbinsHost &host);
/// Whether `figure` is left out of them for that reason.
bool is_told_by_frame(const Figure &figure, const GubbinsHost &host);

/// Puts the figures that have a budget into the columns of `plan`, or only those that it names, and after them
/// `FRAME_FIGURES` where one of them needs those. Answers the reason where there is none.
std::string choose_budgets(WatchPlan &plan);

} // namespace gubbins::remote
