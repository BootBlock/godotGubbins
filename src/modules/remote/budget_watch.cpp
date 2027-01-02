#include "modules/remote/budget_watch.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <optional>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/performance.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/figures/live_figures.h"
#include "core/gubbins_host.h"
#include "core/text.h"
#include "modules/remote/experiment.h"
#include "modules/remote/fixed_time.h"
#include "modules/remote/headless_view.h"
#include "modules/remote/time_control.h"

namespace gubbins::remote {

namespace {

constexpr double NO_VALUE = std::numeric_limits<double>::quiet_NaN();
/// The host asks the system for the screen, which is slow.
constexpr std::int64_t PACE_USEC = 1'000'000;
constexpr std::array<const char *, 4> FRAME_FIGURES{ "frame.mean", "work.mean", "physics.mean", "process.mean" };
constexpr const char *FRAME_BUDGET = "frame_ms";

/// Counts each change that a host tells of.
std::uint64_t revision = 1;
void on_host_changed() {
	++revision;
}

godot::Callable host_listener() {
	return callable_mp_static(&on_host_changed);
}

BudgetKind kind_of(const Figure &figure) {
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

bool needs_picture(const Figure &figure) {
	if (kind_of(figure) != BudgetKind::PLAIN || figure.needs_render_time()) {
		return true;
	}
	return figure.source == FigureSource::MONITOR &&
			(figure.monitor == godot::Performance::RENDER_TOTAL_OBJECTS_IN_FRAME || figure.monitor == godot::Performance::RENDER_TOTAL_PRIMITIVES_IN_FRAME ||
					figure.monitor == godot::Performance::RENDER_TOTAL_DRAW_CALLS_IN_FRAME);
}

bool is_mean(const Figure &figure) {
	return figure.source == FigureSource::SAMPLER && figure.statistic == Statistic::MEAN;
}

std::string listed(const std::vector<std::string> &names) {
	std::string text;
	for (const std::string &name : names) {
		text += (text.empty() ? "" : ", ") + name;
	}
	return text;
}

} // namespace

std::string BudgetWatch::choose(WatchPlan &plan) {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	const godot::StringName tier = host->tier_name();
	struct Choice {
		std::string id;
		bool is_mean = false;
	};
	std::map<std::string, Choice> by_budget;
	for (const godot::String &known : LiveFigures::known_ids()) {
		const std::string id = utf8_of(known);
		const std::optional<Figure> figure = resolve_figure(id, *host.ptr());
		if (!figure.has_value() || figure->budget.is_empty() || !(host->budget(figure->budget, tier) > 0.0)) {
			continue;
		}
		Choice &choice = by_budget[utf8_of(godot::String(figure->budget))];
		if (choice.id.empty() || (is_mean(*figure) && !choice.is_mean)) {
			choice = { id, is_mean(*figure) };
		}
	}
	std::vector<std::string> all;
	std::vector<std::string> chosen;
	for (const auto &[budget, choice] : by_budget) {
		all.push_back(choice.id);
		// It is the same fact as the time of the frame, and one fault counts once.
		if (choice.id != "fps" || !by_budget.contains(FRAME_BUDGET)) {
			chosen.push_back(choice.id);
		}
	}
	if (all.empty()) {
		return "This project has no budget. Put them into a GubbinsBudget resource, which the guide `budget` shows, and begin the watch again.";
	}
	if (!plan.columns.empty()) {
		for (const std::string &name : plan.columns) {
			if (std::find(all.begin(), all.end(), name) == all.end()) {
				return name + " is no figure with a budget. These have one: " + listed(all) + ".";
			}
		}
		chosen = plan.columns;
	}
	if (chosen.size() > MOST_FIGURES) {
		return std::to_string(chosen.size()) + " figures have a budget, and a watch judges at most " + std::to_string(MOST_FIGURES) + ". Name some of them in `names`: " + listed(chosen) + ".";
	}
	plan.columns = std::move(chosen);
	for (const char *needed : FRAME_FIGURES) {
		if (std::find(plan.columns.begin(), plan.columns.end(), needed) == plan.columns.end()) {
			plan.columns.emplace_back(needed);
			++plan.helpers;
		}
	}
	return {};
}

BudgetWatch::BudgetWatch(const WatchPlan &plan) {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	for (std::size_t column = 0; column < plan.columns.size() - plan.helpers; ++column) {
		// `LiveWatch::make` took each of them before, so each is there.
		const std::optional<Figure> figure = resolve_figure(plan.columns[column], *host.ptr());
		if (!figure.has_value()) {
			continue;
		}
		figures_.push_back({ column, figure->budget, kind_of(*figure), figure->higher_is_worse, needs_picture(*figure), {} });
		run_.add_figure(column, figure->higher_is_worse);
	}
	for (std::size_t index = 0; index < FRAME_FIGURES.size(); ++index) {
		frame_columns_[index] = static_cast<std::size_t>(std::find(plan.columns.begin(), plan.columns.end(), FRAME_FIGURES[index]) - plan.columns.begin());
	}
	begun_.reserve(figures_.size());
	// No break is open yet.
	read_budgets(*host.ptr(), [](Judged &) {});
}

BudgetWatch::~BudgetWatch() {
	listen_to({});
}

void BudgetWatch::listen_to(godot::ObjectID host) {
	const auto with = [](godot::ObjectID id, const auto &work) {
		if (godot::Object *object = godot::ObjectDB::get_instance(id)) {
			work(*object);
		}
	};
	// Several watches listen to one host.
	with(host_id_, [](godot::Object &object) { object.disconnect("changed", host_listener()); });
	with(host, [](godot::Object &object) { object.connect("changed", host_listener(), godot::Object::CONNECT_REFERENCE_COUNTED); });
	host_id_ = host;
	revision_ = 0;
}

void BudgetWatch::read_pace(const GubbinsHost &host, std::int64_t now_usec) {
	if (now_usec - pace_read_usec_ >= PACE_USEC) {
		pace_read_usec_ = now_usec;
		pace_ = { .cap_ms = host.frame_cap_ms(), .slowest_ms = NO_VALUE, .waits_in_draw = host.waits_in_draw() };
	}
}

template <typename OnLost>
void BudgetWatch::read_budgets(const GubbinsHost &host, const OnLost &on_lost) {
	if (const godot::ObjectID id(host.get_instance_id()); id != host_id_) {
		listen_to(id);
	}
	if (revision_ == revision) {
		return;
	}
	revision_ = revision;
	const godot::StringName tier = host.tier_name();
	for (std::size_t index = 0; index < figures_.size(); ++index) {
		if (run_.set_budget(index, host.budget(figures_[index].budget, tier))) {
			on_lost(figures_[index]);
		}
	}
}

BudgetWatch::Reasons BudgetWatch::reasons_of(const GubbinsHost &host) {
	Reasons reasons;
	const godot::DisplayServer *display = godot::DisplayServer::get_singleton();
	if (HeadlessView::size().has_value()) {
		reasons.picture = NotJudged::NO_WINDOW;
	} else if (!display->window_can_draw()) {
		reasons.picture = NotJudged::MINIMISED;
	} else if (godot::OS::get_singleton()->is_in_low_processor_usage_mode()) {
		reasons.picture = NotJudged::ONLY_CHANGES;
	}
	if (!host.measures_play()) {
		reasons.all = NotJudged::GAME_SAYS_NO;
	} else if (Experiment::shared().is_running()) {
		reasons.all = NotJudged::EXPERIMENT;
	} else if (TimeControl::paused_by() == PausedBy::AGENT) {
		reasons.all = NotJudged::PAUSED;
	} else if (FixedTime::frames_a_second().has_value() || godot::Engine::get_singleton()->get_time_scale() != 1.0) {
		reasons.all = NotJudged::OTHER_CLOCK;
	}
	return reasons;
}

std::span<const std::int64_t> BudgetWatch::judge(std::span<const double> row, std::int64_t now_usec, std::uint32_t watch, WatchEvents &events) {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	read_pace(*host.ptr(), now_usec);
	read_budgets(*host.ptr(), [&](Judged &figure) { figure.episode.lose(events, now_usec); });
	const Reasons reasons = reasons_of(*host.ptr());
	run_.add_time(reasons.all == NotJudged::GAME_SAYS_NO, now_usec);

	const auto [mean, work, physics, process] = frame_columns_;
	const logic::FrameTimes frame{ .mean_ms = row[mean], .slowest_ms = NO_VALUE, .work_ms = row[work], .scripts_ms = row[physics] + row[process] };
	pace_.mean_frame_ms = row[mean];
	begun_.clear();
	for (std::size_t index = 0; index < figures_.size(); ++index) {
		Judged &figure = figures_[index];
		const double budget = run_.budget(index);
		if (std::isnan(budget)) {
			continue;
		}
		const std::optional<NotJudged> why = reasons.all.has_value() || !figure.needs_picture ? reasons.all : reasons.picture;
		const BudgetRow judged = why.has_value() ? BudgetRow{ .why = *why } : budget_row(figure.kind, row[figure.column], budget, figure.higher_is_worse, frame, pace_);
		const BrokenBudget broken{ figure.column, budget, figure.higher_is_worse };
		std::int64_t number = 0;
		switch (run_.add_row(index, judged, now_usec)) {
			case BudgetJudge::Change::BROKEN:
				number = figure.episode.begin(events, watch, now_usec, judged.value, broken);
				break;
			case BudgetJudge::Change::MENDED:
				figure.episode.end(events, now_usec);
				break;
			case BudgetJudge::Change::LOST:
				figure.episode.lose(events, now_usec);
				break;
			case BudgetJudge::Change::NONE:
				number = judged.row == BudgetJudge::Row::OVER ? figure.episode.go_on(events, watch, now_usec, judged.value, broken) : 0;
				break;
		}
		if (number != 0) {
			begun_.push_back(number);
		}
	}
	return begun_;
}

} // namespace gubbins::remote
