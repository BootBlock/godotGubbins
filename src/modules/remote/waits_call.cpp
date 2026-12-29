#include "modules/remote/waits_call.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/classes/timer.hpp>
#include <godot_cpp/classes/tween.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/running_tree.h"
#include "core/text.h"
#include "core/tree_walk.h"
#include "modules/remote/node_access.h"

namespace gubbins::remote {

namespace {

/// The nodes that one step of the walk looks at.
constexpr std::int64_t NODES_A_STEP = 16;
/// The most signals that an answer names.
constexpr std::size_t MOST_NAMED = 20;

/// The place of an object in the order in which the engine made its objects. It is a part of the object's number
/// (`ObjectDB::add_instance`), and not promised.
std::uint64_t order_of(std::uint64_t id) {
	constexpr unsigned SLOT_BITS = 24;
	constexpr unsigned ORDER_BITS = 39;
	return (id >> SLOT_BITS) & ((std::uint64_t{ 1 } << ORDER_BITS) - 1);
}

/// The waits for one signal.
struct Waits {
	std::int64_t count = 0;
	/// The order of the first of them.
	std::uint64_t order = 0;
};

/// Knows an `await` by the connection that it makes: to an object that keeps the function that waits.
class AwaitReader {
public:
	Waits read(const godot::Object &emitter, const godot::StringName &signal) const {
		Waits waits;
		const godot::TypedArray<godot::Dictionary> connections = emitter.get_signal_connection_list(signal);
		for (std::int64_t index = 0; index < connections.size(); ++index) {
			const godot::Callable callable = godot::Dictionary(connections[index])["callable"];
			if (callable.get_method() != method_) {
				continue;
			}
			const godot::Object *target = callable.get_object();
			if (target != nullptr && target->get_class() == class_) {
				const std::uint64_t order = order_of(target->get_instance_id());
				waits.order = waits.count == 0 ? order : std::min(waits.order, order);
				++waits.count;
			}
		}
		return waits;
	}

	/// Whether this engine shows a wait in the way that `read` knows: a small script waits, and is then let go.
	bool is_true_here() const {
		const godot::Ref<godot::Script> script = godot::ClassDBSingleton::get_singleton()->instantiate("GDScript");
		if (script.is_null()) {
			return false;
		}
		script->set_source_code("extends RefCounted\nsignal came\nfunc wait() -> void:\n\tawait came\n");
		if (script->reload() != godot::OK) {
			return false;
		}
		godot::Ref<godot::RefCounted> waiter;
		waiter.instantiate();
		waiter->set_script(script);
		const godot::StringName came("came");
		if (!waiter->has_signal(came) || read(*waiter.ptr(), came).count != 0) {
			return false;
		}
		waiter->call("wait");
		const bool is_seen = read(*waiter.ptr(), came).count == 1;
		waiter->emit_signal(came);
		return is_seen && read(*waiter.ptr(), came).count == 0;
	}

private:
	const godot::String class_{ "GDScriptFunctionState" };
	const godot::StringName method_{ "_signal_callback" };
};

class WaitsWork : public Work {
public:
	Progress step() override {
		const auto frame = static_cast<std::int64_t>(godot::Engine::get_singleton()->get_process_frames());
		if (!has_begun_) {
			has_begun_ = true;
			first_frame_ = frame;
			begin();
			return is_known_ ? Progress::GOES_ON : Progress::DONE;
		}
		const bool is_done = walk_.step(NODES_A_STEP, [this](const godot::Node &node) {
			++looked_at_;
			look_at(node, signals_of(node), [&node] { return path_text(node); });
			return std::int64_t{ 0 };
		});
		frames_ = frame - first_frame_ + 1;
		return is_done || !walk_.under_way() ? Progress::DONE : Progress::GOES_ON;
	}

	Answer answer() override {
		Answer answer;
		answer.fields = { { "is_known", is_known_ }, { "waits", count_ }, { "signals", signals_ }, { "looked_at", looked_at_ }, { "frames", frames_ } };
		std::sort(first_.begin(), first_.end(), is_before);
		for (const Line &line : first_) {
			answer.long_text.add("\n    " + line.text);
		}
		return answer;
	}

private:
	using Signals = std::vector<godot::StringName>;
	struct Line {
		std::uint64_t order = 0;
		std::string text;
	};
	static bool is_before(const Line &one, const Line &other) { return one.order < other.order; }

	void begin() {
		static const bool is_true_here = reader_.is_true_here();
		is_known_ = is_true_here;
		godot::SceneTree *tree = running_tree();
		if (!is_known_ || tree == nullptr) {
			return;
		}
		look_at(*tree, class_signals(*tree), [] { return std::string("SceneTree"); });
		const godot::TypedArray<godot::Tween> tweens = tree->get_processed_tweens();
		for (std::int64_t index = 0; index < tweens.size(); ++index) {
			if (const godot::Ref<godot::Tween> tween = tweens[index]; tween.is_valid()) {
				look_at(*tween.ptr(), class_signals(*tween.ptr()), [] { return std::string("a tween"); });
			}
		}
		walk_.begin();
	}

	/// Looks at each signal of `emitter`. `name` makes the text for it, only where a line needs one.
	template <typename Name>
	void look_at(const godot::Object &emitter, const Signals &signals, Name &&name) {
		for (const godot::StringName &signal : signals) {
			if (!emitter.has_connections(signal)) {
				continue;
			}
			const Waits waits = reader_.read(emitter, signal);
			if (waits.count == 0) {
				continue;
			}
			count_ += waits.count;
			++signals_;
			if (first_.size() == MOST_NAMED) {
				const auto last = std::max_element(first_.begin(), first_.end(), is_before);
				if (last->order < waits.order) {
					continue;
				}
				first_.erase(last);
			}
			std::string text = name() + ": " + utf8_of(godot::String(signal));
			if (waits.count > 1) {
				text += " (" + std::to_string(waits.count) + " waits)";
			}
			first_.push_back({ waits.order, text + timer_note(emitter) });
		}
	}

	/// How long a Timer node still runs, or empty for any other object.
	static std::string timer_note(const godot::Object &emitter) {
		const auto *timer = godot::Object::cast_to<godot::Timer>(&emitter);
		if (timer == nullptr) {
			return {};
		}
		if (timer->is_stopped()) {
			return ", the timer is stopped";
		}
		const std::string left = utf8_of(godot::String::num(timer->get_time_left(), 1)) + " s left";
		return ", " + left + (timer->is_paused() || !timer->can_process() ? ", the timer is paused" : "");
	}

	/// The signals that a class of the engine or of an extension has, asked once for each class.
	const Signals &class_signals(const godot::Object &object) {
		const godot::String name = object.get_class();
		const auto [found, is_new] = classes_.try_emplace(utf8_of(name));
		if (is_new) {
			add_names(godot::ClassDBSingleton::get_singleton()->class_get_signal_list(name), found->second);
		}
		return found->second;
	}

	/// The same with the signals of the node's script. A signal that the game added with `add_user_signal` is not there.
	const Signals &signals_of(const godot::Node &node) {
		const godot::Ref<godot::Script> script = node.get_script();
		if (script.is_null()) {
			return class_signals(node);
		}
		const auto [found, is_new] = scripts_.try_emplace(script->get_instance_id());
		if (is_new) {
			found->second = class_signals(node);
			add_names(script->get_script_signal_list(), found->second);
		}
		return found->second;
	}

	static void add_names(const godot::TypedArray<godot::Dictionary> &list, Signals &names) {
		for (std::int64_t index = 0; index < list.size(); ++index) {
			names.push_back(godot::StringName(godot::String(godot::Dictionary(list[index])["name"])));
		}
	}

	const AwaitReader reader_;
	bool has_begun_ = false;
	bool is_known_ = false;
	TreeWalk walk_;
	std::unordered_map<std::string, Signals> classes_;
	std::unordered_map<std::uint64_t, Signals> scripts_;
	/// The first signals by their order, at most `MOST_NAMED`.
	std::vector<Line> first_;
	std::int64_t count_ = 0;
	std::int64_t signals_ = 0;
	std::int64_t looked_at_ = 0;
	std::int64_t first_frame_ = 0;
	std::int64_t frames_ = 0;
};

} // namespace

Call waits_call() {
	return { "waits", nullptr, [](const JsonObject &, Answer &) { return std::make_unique<WaitsWork>(); } };
}

} // namespace gubbins::remote
