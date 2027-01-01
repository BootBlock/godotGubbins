#include "modules/remote/experiment.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/performance.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/classes/xr_interface.hpp>
#include <godot_cpp/classes/xr_server.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/gubbins_probes.h"
#include "core/running_tree.h"
#include "core/text.h"
#include "modules/remote/frame_pace.h"
#include "modules/remote/time_control.h"
#include "modules/remote/value_text.h"

namespace gubbins::remote {

namespace {

const char *const SIGNAL_PROCESS = "process_frame";
const char *const SIGNAL_PRE_DRAW = "frame_pre_draw";
constexpr std::int64_t USEC_A_SECOND = 1'000'000;

std::int64_t now_usec() {
	return static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec());
}

/// How an end that is not `BACK` goes on after the name of the place.
const char *end_text(logic::ChangeEnd end) {
	switch (end) {
		case logic::ChangeEnd::BACK:
			break;
		case logic::ChangeEnd::KEPT:
			return " has a value that the game wrote in the meantime, and keeps it.";
		case logic::ChangeEnd::REFUSED:
			return " did not take its own value again, because the game's setter made another one of it.";
		case logic::ChangeEnd::UNUSED:
			return " is back, but the game had put it out of use before that.";
		case logic::ChangeEnd::UNCHECKED:
			return " was set to the value for the end, not checked, because Godot tells nobody what it has.";
		case logic::ChangeEnd::GONE:
			return " is gone.";
	}
	return " is back.";
}

/// Adds `line` where it is not there yet: a value can be in two rows.
void add_once(std::vector<std::string> &lines, std::string line) {
	if (std::find(lines.begin(), lines.end(), line) == lines.end()) {
		lines.push_back(std::move(line));
	}
}

} // namespace

Experiment &Experiment::shared() {
	static Experiment experiment;
	return experiment;
}

std::string Experiment::begin(Plan plan) {
	if (is_running()) {
		return "An experiment of " + (plan.client == plan_.client ? std::string("yours") : "another agent") + " runs, for about " + std::to_string(left_s()) +
				" s more. Two at once would spoil each other.";
	}
	godot::SceneTree *tree = running_tree();
	if (tree == nullptr || tree->get_root() == nullptr) {
		return "This game has no scene tree.";
	}
	if (const godot::Ref<godot::XRInterface> headset = godot::XRServer::get_singleton()->get_primary_interface(); plan.measures && headset.is_valid() && headset->is_initialized()) {
		return "A headset shows this game, and a picture that changes in turns would flicker before the eyes of its user. Give `measure` false.";
	}
	std::vector<std::size_t> settle_frames;
	for (const Candidate &candidate : plan.candidates) {
		settle_frames.push_back(candidate.settle_frames);
	}
	std::optional<logic::TurnMeter> meter;
	if (plan.measures) {
		meter.emplace(logic::TurnMeter::Plan{ std::move(settle_frames), TURN_FIGURES, static_cast<std::uint32_t>(now_usec()) });
	}
	plan_ = std::move(plan);
	told_ = {};
	without_ = 0;
	told_.measures = plan_.measures;
	told_.are_effects = plan_.are_effects;
	told_.left_out = std::move(plan_.left_out);
	told_.notes = std::move(plan_.notes);
	journals_.clear();
	journals_.resize(plan_.candidates.size());
	ends_.assign(plan_.candidates.size(), {});
	std::vector<std::string> noticed;
	for (std::size_t index = 0; index < plan_.candidates.size(); ++index) {
		Candidate &candidate = plan_.candidates[index];
		told_.rows.push_back({ candidate.name, {}, {} });
		if (!candidate.changes_line.empty()) {
			told_.changes.push_back(candidate.changes_line);
			noticed.push_back(candidate.changes_line);
		}
		for (auto &[place, value] : candidate.changes) {
			if (candidate.changes_line.empty()) {
				told_.changes.push_back(place->name() + ": " + value_text(place->read().value_or(godot::Variant())) + " -> " + value_text(value));
				// Without the game's own value, which can be private, and a picture of the game shows the notice.
				noticed.push_back(place->name() + " = " + value_text(value));
			}
			journals_[index].add(std::move(place), std::move(value));
		}
	}
	tree_id_ = godot::ObjectID(tree->get_instance_id());
	AgentLink::set_changing(true);
	guards_.add(*tree->get_root());
	watch_frames(true);
	if (plan_.measures) {
		told_.state = ExperimentState::MEASURES;
		ends_usec_ = now_usec() + plan_.time.most_s * USEC_A_SECOND;
		meter_ = std::move(meter);
		begin_measuring(*tree);
	} else {
		told_.state = ExperimentState::KEEPS;
		ends_usec_ = now_usec() + plan_.time.keep_s * USEC_A_SECOND;
		hold_end([this] { give(0); });
		if (is_running()) {
			notice_.show(std::move(noticed), left_s());
		}
	}
	return {};
}

template <typename Work>
void Experiment::hold_end(Work &&work) {
	++holds_;
	work();
	if (--holds_ == 0 && held_end_.has_value()) {
		end(*std::exchange(held_end_, std::nullopt));
	}
}

bool Experiment::give_up(std::size_t index, std::string reason) {
	if (!plan_.are_effects) {
		end(std::move(reason));
		return false;
	}
	take_back();
	told_.rows[index].problem = std::move(reason);
	const std::size_t all = told_.rows.size() - 1;
	if (plan_.ends_with_all && index != all && meter_->is_preparing()) {
		// The row of all of them goes on without this one. No round has counted it yet.
		journals_[all].leave_out(journals_[index]);
		ExperimentTold::Row &row = told_.rows[all];
		row.name += (without_ == 0 ? ", without " : " and ") + told_.rows[index].name;
		++without_;
		told_.changes[all] = count_line(row.name, journals_[all].changes().size());
		if (journals_[all].changes().empty()) {
			row.problem = "Not measured, because none of them could be measured.";
		}
	}
	return true;
}

bool Experiment::give(std::size_t index) {
	Journal &journal = journals_[index];
	given_ = index;
	const std::optional<std::size_t> altered = journal.give();
	const auto is_gone = [](const Journal::Change &change) { return !change.own.has_value() || !change.given.has_value(); };
	// A particle system that the game freed costs nothing in any turn, so the others of its effect are still measured.
	const bool goes_on_without = plan_.are_effects && !std::all_of(journal.changes().begin(), journal.changes().end(), is_gone);
	for (const Journal::Change &change : journal.changes()) {
		if (is_gone(change)) {
			if (goes_on_without) {
				continue;
			}
			return give_up(index, change.place->name() + " is gone, so it cannot be changed.");
		}
		if (change.given == change.own) {
			if (std::string why = change.place->problem(); !why.empty()) {
				return give_up(index, std::move(why));
			}
			return give_up(index, "The game did not take the new value of " + change.place->name() + ", or it had that value already.");
		}
	}
	if (altered.has_value()) {
		return give_up(index, "Another one of these changes also alters " + journal.changes()[*altered].place->name() + ". Try them one after the other.");
	}
	return true;
}

void Experiment::take_back() {
	if (given_.has_value()) {
		const std::size_t index = *std::exchange(given_, std::nullopt);
		ends_[index] = journals_[index].take_back();
	}
}

void Experiment::tell_ends(const Journal &journal, const std::vector<logic::ChangeEnd> &ends) {
	for (std::size_t index = 0; index < ends.size(); ++index) {
		const logic::ChangePlace<godot::Variant> &place = *journal.changes()[index].place;
		if (const std::string why = place.problem(); ends[index] == logic::ChangeEnd::REFUSED && !why.empty()) {
			add_once(told_.not_back, why);
		} else if (ends[index] != logic::ChangeEnd::BACK) {
			add_once(ends[index] == logic::ChangeEnd::UNCHECKED ? told_.unchecked : told_.not_back, place.name() + end_text(ends[index]));
		}
	}
}

void Experiment::end(std::string reason) {
	if (!is_running()) {
		return;
	}
	if (holds_ > 0) {
		if (!held_end_.has_value()) {
			held_end_ = std::move(reason);
		}
		return;
	}
	// A setter of the game that this calls may end it again.
	const bool measured = std::exchange(told_.state, ExperimentState::ENDED) == ExperimentState::MEASURES;
	take_back();
	for (std::size_t index = 0; index < journals_.size(); ++index) {
		tell_ends(journals_[index], ends_[index]);
	}
	watch_frames(false);
	guards_.remove();
	notice_.hide();
	if (measured) {
		end_measuring();
	}
	AgentLink::set_changing(false);
	told_.problem = std::move(reason);
	journals_.clear();
	plan_.candidates.clear();
}

ExperimentTold Experiment::told(const std::string &client) const {
	ExperimentTold told = told_;
	told.is_foreign = told.state != ExperimentState::NONE && plan_.client != client;
	told.left_s = left_s();
	return told;
}

std::string Experiment::line() const {
	return is_running() ? experiment_line(told_.changes.size(), left_s(), told_.measures) : std::string();
}

std::vector<std::string> Experiment::held_lines() {
	std::vector<std::string> lines;
	if (is_running()) {
		lines.push_back(line());
	}
	return lines;
}

void Experiment::forget(const std::string &client) {
	if (is_running() && plan_.client == client) {
		end("The agent that began it is gone.");
	}
}

std::int64_t Experiment::left_s() const {
	if (!is_running()) {
		return 0;
	}
	const std::int64_t of_time = std::max<std::int64_t>(0, (ends_usec_ - now_usec() + USEC_A_SECOND - 1) / USEC_A_SECOND);
	if (!meter_.has_value() || sampler_.is_null()) {
		return of_time;
	}
	return std::min(of_time, needed_for_frames_s());
}

std::int64_t Experiment::needed_for_frames_s() const {
	// Before the first turn is over, only the engine's own count is there.
	const double of_turns = turn_pace_.frame_s();
	const double frame_s = of_turns > 0.0 ? of_turns : 1.0 / std::max(godot::Engine::get_singleton()->get_frames_per_second(), 1.0);
	return static_cast<std::int64_t>(std::ceil(static_cast<double>(meter_->left_frames()) * frame_s));
}

bool Experiment::show(std::size_t state) {
	const std::optional<std::size_t> wanted = state == 0 ? std::nullopt : std::optional(state - 1);
	if (wanted == given_) {
		return true;
	}
	if (given_.has_value()) {
		const std::size_t before = *given_;
		take_back();
		for (std::size_t index = 0; index < ends_[before].size(); ++index) {
			const std::string name = journals_[before].changes()[index].place->name();
			if (ends_[before][index] == logic::ChangeEnd::KEPT && !plan_.renews) {
				if (!give_up(before, "Not measured: the game writes " + name + " itself. `hold` writes the value again before each draw.")) {
					return false;
				}
				break;
			}
			// Else the next turn would take the changed value for the game's own, and the value of the game would be lost.
			if (ends_[before][index] == logic::ChangeEnd::REFUSED) {
				if (!give_up(before, "Not measured: the game did not take its own value of " + name + " again.")) {
					return false;
				}
				break;
			}
			if (ends_[before][index] == logic::ChangeEnd::UNUSED) {
				if (!give_up(before, "Not measured: the game put " + name + " out of use.")) {
					return false;
				}
				break;
			}
		}
	}
	return !wanted.has_value() || !told_.rows[*wanted].problem.empty() || give(*wanted);
}

void Experiment::measure() {
	const double card_ms = godot::RenderingServer::get_singleton()->viewport_get_measured_render_time_gpu(viewport_);
	// The renderer gives 0 as long as it has no time of the card, and always without a window.
	const std::array<double, TURN_FIGURES> figures{ card_ms > 0.0 ? card_ms : std::numeric_limits<double>::quiet_NaN(), sampler_->get_last(GubbinsSampler::PART_WORK) };
	others_.sample();
	turn_pace_.on_frame(now_usec());
	if (!others_.is_ready()) {
		return;
	}
	// The agent can let a held game go on, or step it.
	told_.stood_still = told_.stood_still && TimeControl::paused_by() != PausedBy::NOBODY && !TimeControl::is_stepping();
	const bool was_preparing = meter_->is_preparing();
	const bool is_turn_over = meter_->on_frame(figures, compilations());
	if (!meter_->problem().empty()) {
		end(meter_->problem());
		return;
	}
	if (is_turn_over) {
		turn_pace_.on_turn_end();
	}
	if (!is_turn_over || !show(meter_->state())) {
		return;
	}
	if (meter_->is_done()) {
		end({});
		return;
	}
	// Each state was drawn once by now, so the pace is known.
	if (const std::int64_t needed_s = needed_for_frames_s(); was_preparing && !meter_->is_preparing() && needed_s * USEC_A_SECOND > ends_usec_ - now_usec()) {
		end("This would take about " + std::to_string(needed_s) + " s more at the pace of this game, and at most " + std::to_string(plan_.time.most_s) + " s are possible. Measure fewer changes.");
		return;
	}
	// Only between turns, so that no turn has more of it than another.
	cover_.tell(left_s());
}

void Experiment::on_frame() {
	if (now_usec() >= ends_usec_) {
		end(told_.state == ExperimentState::MEASURES ? "The measurement took longer than " + std::to_string(plan_.time.most_s) + " s. Measure fewer changes." : std::string());
		return;
	}
	if (told_.state == ExperimentState::MEASURES) {
		hold_end([this] { measure(); });
	} else {
		notice_.tell(left_s());
	}
}

void Experiment::TurnEnd::turn_ended() {
	if (!experiment_.told_.card.empty()) {
		experiment_.hold_end([this] { experiment_.drawer_.draw_if_nobody_did(); });
	}
	if (experiment_.plan_.renews) {
		// A game without a window tells of no draw.
		on_shared_draw();
	}
}

void Experiment::on_shared_frame() {
	shared().on_frame();
}

void Experiment::on_shared_draw() {
	Experiment &experiment = shared();
	if (experiment.given_.has_value()) {
		experiment.hold_end([&experiment] { experiment.journals_[*experiment.given_].renew(); });
	}
}

void Experiment::watch_frames(bool is_on) {
	const godot::Callable frame = callable_mp_static(&Experiment::on_shared_frame);
	const godot::Callable draw = callable_mp_static(&Experiment::on_shared_draw);
	godot::RenderingServer *renderer = godot::RenderingServer::get_singleton();
	godot::Object *tree = godot::ObjectDB::get_instance(tree_id_);
	if (is_on) {
		tree->connect(SIGNAL_PROCESS, frame);
		MainLoopHooks::add_turn_listener(&turn_end_);
		if (plan_.renews) {
			renderer->connect(SIGNAL_PRE_DRAW, draw);
		}
		return;
	}
	MainLoopHooks::remove_turn_listener(&turn_end_);
	if (tree != nullptr) {
		tree->disconnect(SIGNAL_PROCESS, frame);
	}
	if (plan_.renews) {
		renderer->disconnect(SIGNAL_PRE_DRAW, draw);
	}
}

void Experiment::begin_measuring(godot::SceneTree &tree) {
	viewport_ = tree.get_root()->get_viewport_rid();
	const godot::Ref<GubbinsProbes> probes = GubbinsProbes::get_shared();
	sampler_ = probes->acquire_sampler();
	turn_pace_ = {};
	probes->acquire_render_time(viewport_);
	holds_game_ = plan_.holds_still && TimeControl::paused_by() == PausedBy::NOBODY;
	if (holds_game_) {
		TimeControl::pause();
	}
	told_.stood_still = TimeControl::paused_by() != PausedBy::NOBODY;
	if (godot::DisplayServer::get_singleton()->get_name() == godot::String("headless")) {
		return;
	}
	told_.card = utf8_of(godot::RenderingServer::get_singleton()->get_video_adapter_name());
	told_.waits_hide_work = godot::RenderingServer::get_singleton()->get_current_rendering_method() == "gl_compatibility";
	cover_.show(left_s());
	add_free_pace(pace_);
	pace_.give();
	drawer_.begin();
	others_.begin();
}

void Experiment::end_measuring() {
	cover_.hide();
	if (std::exchange(holds_game_, false)) {
		TimeControl::resume();
	}
	told_.others = others_.end();
	tell_ends(pace_, pace_.take_back());
	pace_ = {};
	const godot::Ref<GubbinsProbes> probes = GubbinsProbes::get_shared();
	probes->release_render_time(viewport_);
	sampler_.unref();
	probes->release_sampler();
	if (meter_->is_done()) {
		std::vector<std::vector<logic::TurnCost>> costs = meter_->costs();
		for (std::size_t index = 0; index < costs.size(); ++index) {
			if (told_.rows[index].problem.empty()) {
				told_.rows[index].costs = std::move(costs[index]);
			}
		}
	}
	meter_.reset();
}

std::uint64_t Experiment::compilations() {
	using godot::Performance;
	constexpr std::array COUNTERS{ Performance::PIPELINE_COMPILATIONS_CANVAS, Performance::PIPELINE_COMPILATIONS_MESH, Performance::PIPELINE_COMPILATIONS_SURFACE,
		Performance::PIPELINE_COMPILATIONS_DRAW, Performance::PIPELINE_COMPILATIONS_SPECIALIZATION };
	double sum = 0.0;
	for (const Performance::Monitor counter : COUNTERS) {
		sum += Performance::get_singleton()->get_monitor(counter);
	}
	return static_cast<std::uint64_t>(sum);
}

} // namespace gubbins::remote
