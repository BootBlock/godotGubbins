#include "modules/remote/remote_calls.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/engine_debugger.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/performance.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/window.hpp>

#include "core/running_tree.h"
#include "core/text.h"
#include "core/tree_walk.h"
#include "modules/remote/experiment.h"
#include "modules/remote/fixed_time.h"
#include "modules/remote/headless_view.h"
#include "modules/remote/live_watches.h"
#include "modules/remote/logic/node_text.h"
#include "modules/remote/open_windows.h"
#include "modules/remote/platform/system.h"
#include "modules/remote/random_seed.h"
#include "modules/remote/time_control.h"

namespace gubbins::remote {

namespace {

/// The most text of one `logs` reply. Its JSON stays below the limit of a message, also where each character needs six.
constexpr std::int64_t MOST_LOG_BYTES = 128 << 10;
/// The most nodes that a `pause` names.
constexpr std::size_t MOST_NAMED_NODES = 10;
/// The nodes that one step of a walk looks at.
constexpr std::int64_t NODES_A_STEP = 256;
constexpr std::int64_t MOST_STEP_FRAMES = 600;

const char *paused_by_word(PausedBy who) {
	switch (who) {
		case PausedBy::GAME:
			return "game";
		case PausedBy::AGENT:
			return "agent";
		case PausedBy::NOBODY:
			break;
	}
	return "";
}

/// What the main thread last told of the scene, for the replies that come without it. The worker's.
struct LastScene {
	std::string name;
	std::string path;
};

std::int64_t frames_begun() {
	return static_cast<std::int64_t>(godot::Engine::get_singleton()->get_process_frames());
}

class StatusWork : public Work {
public:
	/// `kept`: the watches for the whole run, whose agent asks.
	StatusWork(const LogRing &ring, std::shared_ptr<LastScene> last, KeptNames kept) : ring_(ring), last_(std::move(last)), kept_(std::move(kept)) {}

	Progress step() override {
		const godot::Engine *engine = godot::Engine::get_singleton();
		frame_ = frames_begun();
		physics_frame_ = static_cast<std::int64_t>(engine->get_physics_frames());
		if (godot::SceneTree *tree = running_tree()) {
			if (HeadlessView::size().has_value()) {
				// What a click counts in: a project that stretches its view has another size there than its window.
				view_ = tree->get_root()->get_visible_rect().size;
				has_project_size_ = HeadlessView::has_project_size();
			}
			if (const godot::Node *scene = tree->get_current_scene()) {
				scene_.name = utf8_of(scene->get_name());
				scene_.path = utf8_of(scene->get_scene_file_path());
			}
		}
		paused_by_ = TimeControl::paused_by();
		awaits_first_step_ = TimeControl::awaits_first_step();
		steps_a_second_ = engine->get_physics_ticks_per_second();
		// The engine counts its frames for a second, or for longer where one frame takes longer, and then says how many.
		const godot::Performance *performance = godot::Performance::get_singleton();
		longest_s_ = std::max(performance->get_monitor(godot::Performance::TIME_PROCESS),
				performance->get_monitor(godot::Performance::TIME_PHYSICS_PROCESS));
		frames_counted_ = static_cast<std::int64_t>(engine->get_frames_per_second());
		add_open_windows(windows_);
		for (const std::string &line : LiveWatches::shared().lines(&watch_line, kept_)) {
			watches_ += (watches_.empty() ? "" : "\n") + line;
		}
		if (!kept_.names.empty()) {
			runs_ = LiveWatches::shared().runs(kept_);
			now_usec_ = static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec());
		}
		experiment_ = Experiment::shared().line();
		return Progress::DONE;
	}

	Answer answer() override {
		*last_ = scene_;
		Answer answer = described(paused_by_ == PausedBy::NOBODY ? "running" : "paused");
		answer.fields.emplace_back("paused_by", std::string(paused_by_word(paused_by_)));
		answer.fields.emplace_back("frame", frame_);
		answer.fields.emplace_back("physics_frame", physics_frame_);
		answer.fields.emplace_back("awaits_first_step", awaits_first_step_);
		if (!watches_.empty()) {
			answer.fields.emplace_back("watches", std::move(watches_));
		}
		if (!kept_.names.empty()) {
			answer.fields.emplace_back("runs", run_lines());
		}
		if (!experiment_.empty()) {
			answer.fields.emplace_back("experiment", std::move(experiment_));
		}
		answer.fields.emplace_back("has_seed", GubbinsRandomSeed::is_set());
		if (const auto frames = FixedTime::frames_a_second()) {
			answer.fields.emplace_back("fixed_frames", *frames);
			answer.fields.emplace_back("steps_a_second", steps_a_second_);
		}
		// Before the first count is over, the engine gives a number that it did not count, and no time.
		if (longest_s_ > 0.0) {
			answer.fields.emplace_back("frames_counted", frames_counted_);
		}
		if (longest_s_ >= 1.0) {
			answer.fields.emplace_back("slow_frame_ms", static_cast<std::int64_t>(longest_s_ * 1'000.0));
		}
		if (view_.has_value()) {
			answer.fields.emplace_back("view_width", std::int64_t{ view_->x });
			answer.fields.emplace_back("view_height", std::int64_t{ view_->y });
			answer.fields.emplace_back("has_project_size", has_project_size_);
		}
		answer.long_text.add(windows_);
		return answer;
	}

	Answer not_begun(std::int64_t silent_ms) const override {
		const bool stopped = has_debugger_ && ring_.ends_with_main_script_error();
		Answer answer = described(ring_.main_crashed() ? "crashed" : stopped ? "stopped_at_error" : "not_answering");
		answer.fields.emplace_back("silent_ms", silent_ms);
		// The main thread stands still, so nothing writes this number now.
		answer.fields.emplace_back("frame", frames_begun());
		return answer;
	}

private:
	/// A line for each watch of `kept_` that began: its name, a space and what it says.
	std::string run_lines() const {
		std::string lines;
		for (const WatchTold &watch : runs_) {
			std::string line = watch.name + " " + run_text(watch, now_usec_);
			// A condition can have line ends.
			std::replace(line.begin(), line.end(), '\n', ' ');
			lines += (lines.empty() ? "" : "\n") + line;
		}
		return lines;
	}

	/// The fields that need no main thread.
	Answer described(const char *state) const {
		const LogRing::Counts counts = ring_.counts();
		const std::optional<std::vector<SystemDialog>> dialogs = system_dialogs();
		Answer answer{ {}, {},
			{ { "state", std::string(state) }, { "scene", last_->name }, { "scene_file", last_->path },
					{ "errors", counts.errors }, { "warnings", counts.warnings }, { "last_log", counts.last }, { "sees_system_windows", dialogs.has_value() } },
			{} };
		if (const auto silence = ring_.silence()) {
			answer.fields.emplace_back("log_ms", static_cast<std::int64_t>(silence->count()));
		}
		for (const SystemDialog &dialog : dialogs.value_or(std::vector<SystemDialog>())) {
			answer.long_text.add("\n  Open message window of the system: " + marked_string(dialog.title) +
					(dialog.text.has_value() ? " with the text " + marked_string(*dialog.text) : ", its text is not known") + ".");
		}
		return answer;
	}

	const LogRing &ring_;
	const std::shared_ptr<LastScene> last_;
	const KeptNames kept_;
	const bool has_debugger_ = godot::EngineDebugger::get_singleton()->is_active();
	std::int64_t frame_ = 0;
	std::int64_t physics_frame_ = 0;
	PausedBy paused_by_ = PausedBy::NOBODY;
	bool awaits_first_step_ = false;
	std::int64_t steps_a_second_ = 0;
	LastScene scene_;
	double longest_s_ = 0.0;
	std::int64_t frames_counted_ = 0;
	std::optional<godot::Vector2i> view_;
	bool has_project_size_ = false;
	logic::TextEntries windows_;
	/// A line for each watch of an agent.
	std::string watches_;
	/// What those of `kept_` say.
	std::vector<WatchTold> runs_;
	std::int64_t now_usec_ = 0;
	/// That an agent changes values of the game now, or empty.
	std::string experiment_;
};

/// Pauses the game, and names the nodes that go on in a pause.
class PauseWork : public Work {
public:
	Progress step() override {
		if (!has_begun_) {
			has_begun_ = true;
			TimeControl::pause();
			Experiment::shared().leave_paused();
			walk_.begin();
		}
		const bool is_done = walk_.step(NODES_A_STEP, [this](const godot::Node &node) {
			if (node.get_process_mode() == godot::Node::PROCESS_MODE_ALWAYS && ++count_ <= MOST_NAMED_NODES) {
				paths_ += (paths_.empty() ? "" : "\n") + utf8_of(godot::String(node.get_path()));
			}
			return std::int64_t{ 0 };
		});
		return is_done || !walk_.under_way() ? Progress::DONE : Progress::GOES_ON;
	}
	Answer answer() override {
		return { {}, paths_, { { "always", static_cast<std::int64_t>(count_) } }, {} };
	}

private:
	bool has_begun_ = false;
	TreeWalk walk_;
	std::size_t count_ = 0;
	std::string paths_;
};

class ResumeWork : public Work {
public:
	Progress step() override {
		was_held_ = TimeControl::resume();
		left_ = TimeControl::paused_by();
		return Progress::DONE;
	}
	Answer answer() override {
		return { {}, {}, { { "was_held", was_held_ }, { "paused_by", std::string(paused_by_word(left_)) } }, {} };
	}

private:
	bool was_held_ = false;
	PausedBy left_ = PausedBy::NOBODY;
};

/// Lets a number of physics frames pass in a paused game.
class StepWork : public Work {
public:
	explicit StepWork(std::int64_t frames) : frames_(frames) {}

	Progress step() override {
		if (!has_begun_) {
			has_begun_ = true;
			if (TimeControl::is_stepping()) {
				refusal_ = Answer::refusal(code::BUSY, "Another step or input is under way. Wait for its end.");
				return Progress::DONE;
			}
			if (TimeControl::paused_by() == PausedBy::NOBODY) {
				refusal_ = Answer::refusal(code::BAD_VALUE, "The game is not paused. Use `pause` first.");
				return Progress::DONE;
			}
			step_ = TimeControl::start_step(frames_);
		}
		return step_ == nullptr || step_->is_over ? Progress::DONE : Progress::NEXT_FRAME;
	}
	Answer answer() override {
		return refusal_.code.empty() ? Answer{ {}, {}, { { "frames", step_ == nullptr ? 0 : step_->ran } }, {} } : std::move(refusal_);
	}

private:
	const std::int64_t frames_;
	bool has_begun_ = false;
	std::shared_ptr<const PauseHold::Step> step_;
	Answer refusal_;
};

class StopWork : public Work {
public:
	Progress step() override {
		godot::SceneTree *tree = running_tree();
		has_tree_ = tree != nullptr;
		if (has_tree_) {
			tree->quit();
		}
		return Progress::DONE;
	}
	Answer answer() override {
		return has_tree_ ? Answer() : Answer::refusal(code::NOT_FOUND, "This game has no scene tree that could quit.");
	}

private:
	bool has_tree_ = false;
};

Answer read_logs(const LogRing &ring, const JsonObject &arguments) {
	const std::optional<LogFilter> filter = log_filter(arguments.texts("kinds"));
	if (!filter.has_value()) {
		return Answer::refusal(code::BAD_VALUE, "`kinds` takes \"error\", \"warning\" and \"output\".");
	}
	const std::int64_t most = std::clamp(arguments.number("most_bytes").value_or(MOST_LOG_BYTES), std::int64_t{ 1 }, MOST_LOG_BYTES);
	const LogPage page = ring.read(arguments.number("after").value_or(0), static_cast<std::size_t>(most), *filter);
	Answer answer{ {}, {},
		{ { "next", page.next }, { "has_more", page.has_more }, { "lost", page.lost },
				{ "entries", static_cast<std::int64_t>(page.entries.size()) } },
		{} };
	answer.redacted = page.redacted;
	answer.messages = log_entries(page);
	return answer;
}

} // namespace

std::vector<Call> base_calls(const LogRing &ring) {
	const auto last = std::make_shared<LastScene>();
	std::vector<Call> calls;
	calls.push_back({ "status", nullptr, [&ring, last](const JsonObject &arguments, Answer & /*refusal*/) {
						 const std::vector<std::string_view> names = arguments.texts("runs");
						 return std::make_unique<StatusWork>(ring, last, KeptNames{ std::string(arguments.text("client").value_or("")), { names.begin(), names.end() } });
					 } });
	calls.push_back({ "logs", [&ring](const JsonObject &arguments) { return read_logs(ring, arguments); }, nullptr });
	calls.push_back({ "pause", nullptr, [](const JsonObject &, Answer &) { return std::make_unique<PauseWork>(); }, true });
	calls.push_back({ "resume", nullptr, [](const JsonObject &, Answer &) { return std::make_unique<ResumeWork>(); }, true });
	calls.push_back({ "step", nullptr, [](const JsonObject &arguments, Answer &) {
						 return std::make_unique<StepWork>(std::clamp(arguments.number("frames").value_or(1), std::int64_t{ 1 }, MOST_STEP_FRAMES));
					 },
			true });
	calls.push_back({ "stop", nullptr, [](const JsonObject &, Answer &) { return std::make_unique<StopWork>(); }, true });
	return calls;
}

} // namespace gubbins::remote
