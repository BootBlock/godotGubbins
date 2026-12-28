#include "modules/remote/remote_calls.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/engine_debugger.hpp>
#include <godot_cpp/classes/node.hpp>

#include "core/running_tree.h"
#include "core/text.h"
#include "core/tree_walk.h"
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

class StatusWork : public Work {
public:
	StatusWork(const LogRing &ring, std::shared_ptr<LastScene> last) : ring_(ring), last_(std::move(last)) {}

	Progress step() override {
		const godot::Engine *engine = godot::Engine::get_singleton();
		frame_ = static_cast<std::int64_t>(engine->get_process_frames());
		physics_frame_ = static_cast<std::int64_t>(engine->get_physics_frames());
		if (godot::SceneTree *tree = running_tree()) {
			if (const godot::Node *scene = tree->get_current_scene()) {
				scene_.name = utf8_of(scene->get_name());
				scene_.path = utf8_of(scene->get_scene_file_path());
			}
		}
		paused_by_ = TimeControl::paused_by();
		return Progress::DONE;
	}

	Answer answer() override {
		*last_ = scene_;
		Answer answer = described(paused_by_ == PausedBy::NOBODY ? "running" : "paused");
		answer.fields.emplace_back("paused_by", std::string(paused_by_word(paused_by_)));
		answer.fields.emplace_back("frame", frame_);
		answer.fields.emplace_back("physics_frame", physics_frame_);
		return answer;
	}

	Answer not_begun(std::int64_t silent_ms) const override {
		const bool stopped = has_debugger_ && ring_.ends_with_main_script_error();
		Answer answer = described(ring_.main_crashed() ? "crashed" : stopped ? "stopped_at_error" : "not_answering");
		answer.fields.emplace_back("silent_ms", silent_ms);
		return answer;
	}

private:
	/// The fields that need no main thread.
	Answer described(const char *state) const {
		const LogRing::Counts counts = ring_.counts();
		return { {}, {},
			{ { "state", std::string(state) }, { "scene", last_->name }, { "scene_file", last_->path },
					{ "errors", counts.errors }, { "warnings", counts.warnings } },
			{} };
	}

	const LogRing &ring_;
	const std::shared_ptr<LastScene> last_;
	const bool has_debugger_ = godot::EngineDebugger::get_singleton()->is_active();
	std::int64_t frame_ = 0;
	std::int64_t physics_frame_ = 0;
	PausedBy paused_by_ = PausedBy::NOBODY;
	LastScene scene_;
};

/// Pauses the game, and names the nodes that go on in a pause.
class PauseWork : public Work {
public:
	Progress step() override {
		if (!has_begun_) {
			has_begun_ = true;
			TimeControl::pause();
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
				refusal_ = Answer::refusal(code::BUSY, "Another step is under way. Wait for its end.");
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
	calls.push_back({ "status", nullptr, [&ring, last](const JsonObject & /*arguments*/, Answer & /*refusal*/) {
						 return std::make_unique<StatusWork>(ring, last);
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
