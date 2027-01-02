#include "modules/remote/budget_choice.h"

#include <algorithm>
#include <map>
#include <optional>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/performance.hpp>

#include "core/figures/live_figures.h"
#include "core/gubbins_host.h"
#include "core/text.h"
#include "modules/remote/headless_view.h"

namespace gubbins::remote {

namespace {

constexpr const char *FRAME_BUDGET = "frame_ms";

bool is_mean(const Figure &figure) {
	return figure.source == FigureSource::SAMPLER && figure.statistic == Statistic::MEAN;
}

/// Each figure that stands for a budget in force, the frames a second among them.
std::vector<std::string> standing_figures(const GubbinsHost &host) {
	struct Choice {
		std::string id;
		bool is_mean = false;
	};
	const godot::StringName tier = host.tier_name();
	std::map<std::string, Choice> by_budget;
	std::vector<std::string> rows;
	for (const godot::String &known : LiveFigures::known_ids()) {
		const std::string id = utf8_of(known);
		const std::optional<Figure> figure = resolve_figure(id, host);
		if (!figure.has_value() || figure->budget.is_empty() || !(host.budget(figure->budget, tier) > 0.0)) {
			continue;
		}
		if (figure->source == FigureSource::SOURCE_ROW) {
			// Several rows of a game can share one budget, and each is a fact of its own.
			rows.push_back(id);
			continue;
		}
		Choice &choice = by_budget[utf8_of(godot::String(figure->budget))];
		if (choice.id.empty() || (is_mean(*figure) && !choice.is_mean)) {
			choice = { id, is_mean(*figure) };
		}
	}
	std::vector<std::string> standing;
	for (const auto &[budget, choice] : by_budget) {
		standing.push_back(choice.id);
	}
	standing.insert(standing.end(), rows.begin(), rows.end());
	return standing;
}

std::string listed(const std::vector<std::string> &names) {
	std::string text;
	for (const std::string &name : names) {
		text += (text.empty() ? "" : ", ") + name;
	}
	return text;
}

} // namespace

BudgetKind budget_kind_of(const Figure &figure) {
	if (figure.source == FigureSource::FRAMES_PER_SECOND) {
		return BudgetKind::RATE;
	}
	if (figure.source != FigureSource::SAMPLER) {
		return BudgetKind::PLAIN;
	}
	switch (figure.part) {
		case GubbinsSampler::PART_FRAME:
			return BudgetKind::FRAME;
		case GubbinsSampler::PART_WORK:
			return BudgetKind::WORK;
		case GubbinsSampler::PART_DRAW:
			return BudgetKind::DRAW;
		default:
			return BudgetKind::PLAIN;
	}
}

NoPicture why_no_picture(bool needs_picture) {
	if (HeadlessView::size().has_value()) {
		return { NotJudged::NO_WINDOW, NotJudged::NO_WINDOW };
	}
	if (needs_picture && !godot::DisplayServer::get_singleton()->window_can_draw()) {
		return { std::nullopt, NotJudged::MINIMISED };
	}
	if (needs_picture && godot::OS::get_singleton()->is_in_low_processor_usage_mode()) {
		return { std::nullopt, NotJudged::ONLY_CHANGES };
	}
	return {};
}

FigureNeed need_of(const Figure &figure) {
	return needs_frame_figures(figure) ? FigureNeed::PICTURE : need_to_read(figure);
}

FigureNeed need_to_read(const Figure &figure) {
	if (figure.needs_render_time() || figure.source == FigureSource::RENDER_INFO) {
		return FigureNeed::PICTURE;
	}
	if (figure.source != FigureSource::MONITOR) {
		return FigureNeed::NOTHING;
	}
	switch (static_cast<godot::Performance::Monitor>(figure.monitor)) {
		case godot::Performance::RENDER_TOTAL_OBJECTS_IN_FRAME:
		case godot::Performance::RENDER_TOTAL_PRIMITIVES_IN_FRAME:
		case godot::Performance::RENDER_TOTAL_DRAW_CALLS_IN_FRAME:
			return FigureNeed::PICTURE;
		case godot::Performance::RENDER_VIDEO_MEM_USED:
		case godot::Performance::RENDER_TEXTURE_MEM_USED:
		case godot::Performance::RENDER_BUFFER_MEM_USED:
		case godot::Performance::RENDER_STREAMING_TEXTURE_MEM_USED:
		case godot::Performance::PIPELINE_COMPILATIONS_CANVAS:
		case godot::Performance::PIPELINE_COMPILATIONS_MESH:
		case godot::Performance::PIPELINE_COMPILATIONS_SURFACE:
		case godot::Performance::PIPELINE_COMPILATIONS_DRAW:
		case godot::Performance::PIPELINE_COMPILATIONS_SPECIALIZATION:
			return FigureNeed::RENDERER;
		default:
			return FigureNeed::NOTHING;
	}
}

std::int64_t sustain_of(const Figure &figure) {
	// One walk of the tree stands for two seconds, so a break needs a second one.
	return BudgetJudge::SUSTAIN_USEC + (figure.needs_census() ? WALK_INTERVAL_USEC : 0);
}

bool is_told_by_frame(const Figure &figure, const GubbinsHost &host) {
	return figure.source == FigureSource::FRAMES_PER_SECOND && host.budget(FRAME_BUDGET, host.tier_name()) > 0.0;
}

std::vector<std::string> budgeted_figures(const GubbinsHost &host) {
	std::vector<std::string> figures = standing_figures(host);
	std::erase_if(figures, [&host](const std::string &id) { return is_told_by_frame(*resolve_figure(id, host), host); });
	return figures;
}

std::string choose_budgets(WatchPlan &plan) {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	plan.judges_all = plan.columns.empty();
	if (plan.judges_all) {
		plan.columns = budgeted_figures(*host.ptr());
		if (plan.columns.size() > WatchPlan::MOST_BUDGETS) {
			return std::to_string(plan.columns.size()) + " figures have a budget, and a watch judges at most " + std::to_string(WatchPlan::MOST_BUDGETS) + ". Name some of them in `names`: " + listed(plan.columns) + ".";
		}
	}
	const std::vector<std::string> all = plan.judges_all ? plan.columns : standing_figures(*host.ptr());
	if (all.empty()) {
		return "This project has no budget. Put them into a GubbinsBudget resource, which the guide `budget` shows, and begin the watch again.";
	}
	for (const std::string &name : plan.columns) {
		if (std::find(all.begin(), all.end(), name) == all.end()) {
			return name + " is none of the figures that a watch on the budgets judges, one for each budget. These are: " + listed(all) + ".";
		}
	}
	if (std::none_of(plan.columns.begin(), plan.columns.end(), [&host](const std::string &id) { return needs_frame_figures(*resolve_figure(id, *host.ptr())); })) {
		return {};
	}
	for (const char *needed : FRAME_FIGURES) {
		if (std::find(plan.columns.begin(), plan.columns.end(), needed) == plan.columns.end()) {
			plan.columns.emplace_back(needed);
			++plan.helpers;
		}
	}
	return {};
}

} // namespace gubbins::remote
