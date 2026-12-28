#include "modules/remote/remote_calls.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/engine_debugger.hpp>
#include <godot_cpp/classes/node.hpp>

#include "core/running_tree.h"
#include "core/text.h"

namespace gubbins::remote {

namespace {

/// The most text of one `logs` reply, and the least that may be asked for.
constexpr std::int64_t DEFAULT_LOG_BYTES = 8'000;
constexpr std::int64_t MOST_LOG_BYTES = 40'000;

/// What the main thread last told of the scene, for the replies that come without it. The worker's.
struct LastScene {
	std::string name;
	std::string path;
};

class StatusWork : public Work {
public:
	StatusWork(const LogRing &ring, std::shared_ptr<LastScene> last) : ring_(ring), last_(std::move(last)) {}

	bool step() override {
		const godot::Engine *engine = godot::Engine::get_singleton();
		frame_ = static_cast<std::int64_t>(engine->get_process_frames());
		physics_frame_ = static_cast<std::int64_t>(engine->get_physics_frames());
		if (godot::SceneTree *tree = running_tree()) {
			is_paused_ = tree->is_paused();
			if (const godot::Node *scene = tree->get_current_scene()) {
				scene_.name = utf8_of(scene->get_name());
				scene_.path = utf8_of(scene->get_scene_file_path());
			}
		}
		return true;
	}

	Answer answer() override {
		*last_ = scene_;
		const char *state = is_paused_ ? "paused" : "running";
		Answer answer = described(state, std::string("The game is ") + state + ".");
		answer.fields.emplace_back("frame", frame_);
		answer.fields.emplace_back("physics_frame", physics_frame_);
		return answer;
	}

	Answer not_begun(std::int64_t silent_ms) const override {
		const bool stopped = has_debugger_ && ring_.ends_with_main_script_error();
		Answer answer = described(stopped ? "stopped_at_error" : "not_answering",
				stopped ? "A script error stopped the game in the debugger. Read the logs."
						: "The game's main thread has not answered for " + std::to_string(silent_ms / 1000) +
								" seconds. Read the logs.");
		answer.fields.emplace_back("silent_ms", silent_ms);
		return answer;
	}

private:
	/// The fields that need no main thread.
	Answer described(const char *state, std::string text) const {
		const LogRing::Counts counts = ring_.counts();
		return { {}, std::move(text),
			{ { "state", std::string(state) }, { "scene", last_->name }, { "scene_file", last_->path },
					{ "errors", counts.errors }, { "warnings", counts.warnings } },
			{} };
	}

	const LogRing &ring_;
	const std::shared_ptr<LastScene> last_;
	const bool has_debugger_ = godot::EngineDebugger::get_singleton()->is_active();
	std::int64_t frame_ = 0;
	std::int64_t physics_frame_ = 0;
	bool is_paused_ = false;
	LastScene scene_;
};

Answer read_logs(const LogRing &ring, const JsonObject &arguments) {
	const std::int64_t most = std::clamp(arguments.number("max_chars").value_or(DEFAULT_LOG_BYTES), std::int64_t{ 1 }, MOST_LOG_BYTES);
	const std::string_view kinds = arguments.text("kinds").value_or("problems");
	if (kinds != "problems" && kinds != "all") {
		return Answer::refusal(code::BAD_VALUE, "`kinds` is \"problems\" or \"all\".");
	}
	const LogPage page =
			ring.read(arguments.number("after").value_or(0), static_cast<std::size_t>(most), kinds == "problems");
	Answer answer;
	for (const LogEntry &entry : page.entries) {
		answer.text += (answer.text.empty() ? "" : "\n") + log_text(entry);
	}
	answer.fields = { { "next", page.next }, { "has_more", page.has_more }, { "lost", page.lost },
		{ "entries", static_cast<std::int64_t>(page.entries.size()) } };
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
	return calls;
}

} // namespace gubbins::remote
