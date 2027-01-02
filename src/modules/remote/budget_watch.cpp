#include "modules/remote/budget_watch.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/gubbins_host.h"
#include "core/logic/pace.h"
#include "modules/remote/budget_choice.h"
#include "modules/remote/experiment.h"
#include "modules/remote/fixed_time.h"
#include "modules/remote/time_control.h"

namespace gubbins::remote {

namespace {

constexpr double NO_VALUE = std::numeric_limits<double>::quiet_NaN();

/// Counts each change that a host tells of.
std::uint64_t revision = 1;
void on_host_changed() {
	++revision;
}

godot::Callable host_listener() {
	return callable_mp_static(&on_host_changed);
}

} // namespace

BudgetWatch::BudgetWatch(const WatchPlan &plan, std::span<const WatchColumn> columns) : is_all_(plan.judges_all) {
	// `LiveWatch::make` took each of them before, so each is there.
	for (std::size_t column = 0; column < plan.columns.size() - plan.helpers; ++column) {
		add(column, plan.columns[column]);
	}
	find_frame_figures(columns);
	// Its plan was made just now from all budgets and figures, and a later change counts up.
	listen_to(godot::ObjectID(GubbinsHost::get_installed()->get_instance_id()));
	revision_ = revision;
	catalogue_revision_ = figure_catalogue_revision();
}

bool BudgetWatch::needs_frame_figures_for(const std::string &id) {
	const std::optional<Figure> figure = resolve_figure(id, *GubbinsHost::get_installed().ptr());
	return figure.has_value() && needs_frame_figures(*figure);
}

void BudgetWatch::find_frame_figures(std::span<const WatchColumn> columns) {
	if (std::none_of(figures_.begin(), figures_.end(), [](const Judged &judged) { return judged.kind != BudgetKind::PLAIN; })) {
		return;
	}
	frame_columns_.emplace();
	for (std::size_t index = 0; index < FRAME_FIGURES.size(); ++index) {
		const auto is_it = [index](const WatchColumn &column) { return column.name == FRAME_FIGURES[index]; };
		(*frame_columns_)[index] = static_cast<std::size_t>(std::find_if(columns.begin(), columns.end(), is_it) - columns.begin());
	}
}

void BudgetWatch::add(std::size_t column, const std::string &id) {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	const std::optional<Figure> figure = resolve_figure(id, *host.ptr());
	if (!figure.has_value()) {
		return;
	}
	figures_.push_back({ column, id, *figure, budget_kind_of(*figure), need_to_judge(*figure), {} });
	needs_picture_ = needs_picture_ || figures_.back().need == FigureNeed::PICTURE;
	run_.add_figure(column, figure->higher_is_worse, sustain_of(*figure));
	run_.set_budget(figures_.size() - 1, budget_of(figures_.back(), *host.ptr(), host->tier_name()));
}

double BudgetWatch::budget_of(const Judged &judged, const GubbinsHost &host, const godot::StringName &tier) const {
	return is_all_ && is_told_by_frame(judged.figure, host) ? NO_VALUE : host.budget(judged.figure.budget, tier);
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

void BudgetWatch::read_budgets(const GubbinsHost &host, WatchEvents &events) {
	if (const godot::ObjectID id(host.get_instance_id()); id != host_id_) {
		listen_to(id);
	}
	if (revision_ == revision && catalogue_revision_ == figure_catalogue_revision()) {
		return;
	}
	revision_ = revision;
	catalogue_revision_ = figure_catalogue_revision();
	const godot::StringName tier = host.tier_name();
	for (std::size_t index = 0; index < figures_.size(); ++index) {
		const std::int64_t last_over_usec = std::isnan(run_.budget(index)) ? 0 : run_.judge(index).last_over_usec();
		if (run_.set_budget(index, budget_of(figures_[index], host, tier))) {
			figures_[index].episode.lose(events, last_over_usec);
		}
	}
	if (!is_all_) {
		return;
	}
	missing_ = budgeted_figures(host);
	std::erase_if(missing_, [this](const std::string &id) { return std::ranges::any_of(figures_, [&id](const Judged &judged) { return judged.id == id; }); });
	const std::size_t room = WatchPlan::MOST_BUDGETS - std::min(figures_.size(), WatchPlan::MOST_BUDGETS);
	left_out_ = missing_.size() - std::min(missing_.size(), room);
	missing_.resize(missing_.size() - left_out_);
}

BudgetsTold BudgetWatch::told() const {
	BudgetsTold told = run_.told();
	told.left_out = left_out_;
	return told;
}

std::optional<NotJudged> BudgetWatch::Reasons::of(FigureNeed need) const {
	if (all.has_value()) {
		return all;
	}
	if (const std::optional<Undrawn> why = why_not_measured(need, undrawn)) {
		return not_judged(*why);
	}
	return need == FigureNeed::PICTURE && draws_only_changes ? std::optional(NotJudged::ONLY_CHANGES) : std::nullopt;
}

BudgetWatch::Reasons BudgetWatch::reasons_of(const GubbinsHost &host, std::optional<Undrawn> undrawn) const {
	Reasons reasons;
	reasons.undrawn = undrawn;
	reasons.draws_only_changes = needs_picture_ && godot::OS::get_singleton()->is_in_low_processor_usage_mode();
	if (!host.measures_play()) {
		reasons.all = NotJudged::GAME_SAYS_NO;
	} else if (Experiment::shared().is_running()) {
		reasons.all = NotJudged::EXPERIMENT;
	} else if (TimeControl::is_paused_by_agent()) {
		reasons.all = NotJudged::PAUSED;
	} else if (FixedTime::frames_a_second().has_value() || godot::Engine::get_singleton()->get_time_scale() != 1.0) {
		reasons.all = NotJudged::OTHER_CLOCK;
	}
	return reasons;
}

void BudgetWatch::begin_row(std::int64_t now_usec, std::optional<Undrawn> undrawn, WatchEvents &events) {
	const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
	read_budgets(*host.ptr(), events);
	reasons_ = reasons_of(*host.ptr(), undrawn);
	run_.add_time(reasons_.all == NotJudged::GAME_SAYS_NO, now_usec);
	// A figure that comes while the row waits is judged from the next row on.
	rows_.resize(figures_.size());
	kept_row_.begin(now_usec);
}

bool BudgetWatch::work_out(std::span<const double> row) {
	logic::FrameTimes frame;
	logic::Pace pace;
	if (frame_columns_.has_value()) {
		const auto [mean, work, physics, process] = *frame_columns_;
		frame = { .mean_ms = row[mean], .slowest_ms = NO_VALUE, .work_ms = row[work], .scripts_ms = row[physics] + row[process] };
		pace = GubbinsHost::get_installed()->pace();
		pace.mean_frame_ms = row[mean];
	}
	bool needs_screen = false;
	for (std::size_t index = 0; index < rows_.size(); ++index) {
		const Judged &judged = figures_[index];
		const double budget = run_.budget(index);
		const std::optional<NotJudged> reason = reasons_.of(judged.need);
		if (std::isnan(budget) || reason.has_value()) {
			rows_[index] = { .why = reason.value_or(NotJudged::NO_VALUE) };
			continue;
		}
		rows_[index] = budget_row(judged.kind, row[judged.column], budget, judged.figure.higher_is_worse, frame, pace);
		// An open break needs no proof.
		needs_screen = needs_screen || (rows_[index].row == BudgetJudge::Row::OVER && judged.kind != BudgetKind::PLAIN && !run_.judge(index).is_open());
	}
	return needs_screen;
}

void BudgetWatch::note_row(std::int64_t usec, std::uint32_t watch, WatchEvents &events) {
	begun_.usec = usec;
	for (std::size_t index = 0; index < rows_.size(); ++index) {
		if (std::isnan(run_.budget(index))) {
			continue;
		}
		if (const std::int64_t number = note(index, rows_[index], usec, watch, events); number != 0) {
			begun_.numbers.push_back(number);
		}
	}
}

const BudgetWatch::Begun &BudgetWatch::judge(std::span<const double> row, std::uint32_t watch, WatchEvents &events) {
	begun_.numbers.clear();
	kept_row_.judge([&] { return work_out(row); }, &GubbinsHost::knows_screen_since, [&](std::int64_t usec) { note_row(usec, watch, events); });
	return begun_;
}

const BudgetWatch::Begun &BudgetWatch::judge_now(std::span<const double> row, std::uint32_t watch, WatchEvents &events) {
	begun_.numbers.clear();
	kept_row_.judge_now([&] { work_out(row); }, [&](std::int64_t usec) { note_row(usec, watch, events); });
	return begun_;
}

std::int64_t BudgetWatch::note(std::size_t index, const BudgetRow &row, std::int64_t now_usec, std::uint32_t watch, WatchEvents &events) {
	WatchEpisode &episode = figures_[index].episode;
	const BudgetJudge::Change change = run_.add_row(index, row, now_usec);
	const BudgetJudge &judge = run_.judge(index);
	const BrokenBudget broken{ figures_[index].column, run_.budget(index), figures_[index].figure.higher_is_worse, judge.break_began_usec() };
	switch (change) {
		case BudgetJudge::Change::BROKEN:
			return episode.begin(events, watch, now_usec, judge.break_worst(), broken);
		case BudgetJudge::Change::MENDED:
			episode.end(events, judge.last_over_usec());
			return 0;
		case BudgetJudge::Change::LOST:
			episode.lose(events, judge.last_over_usec());
			return 0;
		case BudgetJudge::Change::NONE:
			break;
	}
	return judge.is_open() && row.row == BudgetJudge::Row::OVER ? episode.go_on(events, watch, now_usec, judge.break_worst(), broken) : 0;
}

} // namespace gubbins::remote
