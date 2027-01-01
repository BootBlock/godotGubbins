#include "modules/remote/experiment.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include <godot_cpp/classes/performance.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/gubbins_probes.h"
#include "core/running_tree.h"

namespace gubbins::remote {

namespace {

const char *const SIGNAL_PROCESS = "process_frame";
const char *const SIGNAL_PRE_DRAW = "frame_pre_draw";
constexpr std::int64_t USEC_A_SECOND = 1'000'000;
constexpr double MSEC_A_SECOND = 1'000.0;

std::int64_t now_usec() {
	return static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec());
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
	plan_ = std::move(plan);
	result_ = {};
	journals_.clear();
	journals_.resize(plan_.candidates.size());
	std::vector<std::size_t> settle_frames;
	for (std::size_t index = 0; index < plan_.candidates.size(); ++index) {
		Candidate &candidate = plan_.candidates[index];
		result_.names.push_back(candidate.name);
		settle_frames.push_back(candidate.settle_frames);
		for (auto &[place, value] : candidate.changes) {
			journals_[index].add(std::move(place), std::move(value));
		}
	}
	tree_id_ = godot::ObjectID(tree->get_instance_id());
	if (plan_.measures) {
		meter_.emplace(logic::TurnMeter::Plan{ std::move(settle_frames), FIGURES, static_cast<std::uint32_t>(now_usec()) });
		viewport_ = tree->get_root()->get_viewport_rid();
		hold_figures(true);
		state_ = State::MEASURES;
		ends_usec_ = now_usec() + MOST_KEPT_S * USEC_A_SECOND;
	} else {
		state_ = State::KEEPS;
		ends_usec_ = now_usec() + std::clamp<std::int64_t>(plan_.keep_s, 1, MOST_KEPT_S) * USEC_A_SECOND;
		journals_.front().give();
		given_ = 0;
	}
	watch_frames(true);
	return {};
}

std::string Experiment::take_back(bool tells) {
	std::string written;
	if (!given_.has_value()) {
		return written;
	}
	Journal &journal = journals_[*std::exchange(given_, std::nullopt)];
	for (const Journal::Taken &taken : journal.take_back()) {
		const std::string name = journal.changes()[taken.change].place->name();
		if (taken.end == logic::ChangeEnd::KEPT) {
			written = name;
		}
		if (!tells || taken.end == logic::ChangeEnd::BACK) {
			continue;
		}
		result_.not_back.push_back(name +
				(taken.end == logic::ChangeEnd::KEPT		 ? " has a value that the game wrote in the meantime, and keeps it."
								: taken.end == logic::ChangeEnd::GONE ? " is gone."
																	 : " was set to the value you gave, not checked."));
	}
	return written;
}

void Experiment::end(std::string reason) {
	if (!is_running()) {
		return;
	}
	take_back(true);
	watch_frames(false);
	if (state_ == State::MEASURES) {
		hold_figures(false);
	}
	if (meter_.has_value() && meter_->is_done()) {
		result_.costs = meter_->costs();
	}
	result_.problem = std::move(reason);
	meter_.reset();
	journals_.clear();
	plan_.candidates.clear();
	state_ = State::ENDED;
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
	const double frames_s = static_cast<double>(meter_->left_frames()) * sampler_->get_mean(GubbinsSampler::PART_FRAME) / MSEC_A_SECOND;
	return std::min(of_time, static_cast<std::int64_t>(std::ceil(frames_s)));
}

bool Experiment::show(std::size_t state) {
	const std::optional<std::size_t> wanted = state == 0 ? std::nullopt : std::optional(state - 1);
	if (wanted == given_) {
		return true;
	}
	if (const std::string written = take_back(false); !written.empty() && !plan_.renews) {
		end("Not measured: the game writes " + written + " itself. `hold` writes the value again before each draw.");
		return false;
	}
	if (wanted.has_value()) {
		journals_[*wanted].give();
		given_ = wanted;
	}
	return true;
}

void Experiment::measure() {
	const double card_ms = godot::RenderingServer::get_singleton()->viewport_get_measured_render_time_gpu(viewport_);
	// The renderer gives 0 as long as it has no time of the card, and always without a window.
	const std::array<double, FIGURES> figures{ card_ms > 0.0 ? card_ms : std::numeric_limits<double>::quiet_NaN(), sampler_->get_last(GubbinsSampler::PART_WORK) };
	meter_->on_frame(figures, compilations());
	if (!meter_->problem().empty()) {
		end(meter_->problem());
		return;
	}
	if (show(meter_->state()) && meter_->is_done()) {
		end({});
	}
}

void Experiment::on_frame() {
	if (now_usec() >= ends_usec_) {
		end(state_ == State::MEASURES ? "The measurement took longer than " + std::to_string(MOST_KEPT_S) + " s. Measure fewer changes." : std::string());
		return;
	}
	if (state_ == State::MEASURES) {
		measure();
	}
}

void Experiment::on_shared_frame() {
	shared().on_frame();
}

void Experiment::on_shared_draw() {
	Experiment &experiment = shared();
	if (experiment.given_.has_value()) {
		experiment.journals_[*experiment.given_].renew();
	}
}

void Experiment::watch_frames(bool is_on) {
	const godot::Callable frame = callable_mp_static(&Experiment::on_shared_frame);
	const godot::Callable draw = callable_mp_static(&Experiment::on_shared_draw);
	godot::RenderingServer *renderer = godot::RenderingServer::get_singleton();
	godot::Object *tree = godot::ObjectDB::get_instance(tree_id_);
	if (is_on) {
		tree->connect(SIGNAL_PROCESS, frame);
		if (plan_.renews) {
			renderer->connect(SIGNAL_PRE_DRAW, draw);
		}
		return;
	}
	if (tree != nullptr) {
		tree->disconnect(SIGNAL_PROCESS, frame);
	}
	if (plan_.renews) {
		renderer->disconnect(SIGNAL_PRE_DRAW, draw);
	}
}

void Experiment::hold_figures(bool is_held) {
	const godot::Ref<GubbinsProbes> probes = GubbinsProbes::get_shared();
	if (is_held) {
		sampler_ = probes->acquire_sampler();
		probes->acquire_render_time(viewport_);
		return;
	}
	probes->release_render_time(viewport_);
	sampler_.unref();
	probes->release_sampler();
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
