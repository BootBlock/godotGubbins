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
/// The connections after which a step takes no further signal.
constexpr std::int64_t CONNECTIONS_A_STEP = 32;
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
	/// The connections that were read for it.
	std::int64_t connections = 0;
};

/// Knows an `await` by the connection that it makes: to an object that keeps the function that waits.
class AwaitReader {
public:
	/// `Object::get_signal_connection_list` is not for this: it copies the connections of every signal of the object, each
	/// time. The engine has no way to give a part of the list, and the list must not outlast the call: it holds the
	/// functions that wait, with all that they hold.
	Waits read(godot::Object &emitter, const godot::StringName &signal) const {
		const godot::Array connections = godot::Signal(&emitter, signal).get_connections();
		Waits waits;
		waits.connections = connections.size();
		for (std::int64_t index = 0; index < connections.size(); ++index) {
			const godot::Callable callable = godot::Dictionary(connections[index])[callable_];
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
	const godot::Variant callable_{ "callable" };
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
		frames_ = frame - first_frame_ + 1;
		for (std::int64_t read = 0; !connected_.empty() && read < CONNECTIONS_A_STEP;) {
			const Connected next = connected_.back();
			connected_.pop_back();
			read += 1 + look_at(next);
		}
		if (connected_.empty()) {
			walk_.step(NODES_A_STEP, [this](const godot::Node &node) {
				++looked_at_;
				add_connected(node, signals_of(node));
				return std::int64_t{ 0 };
			});
		}
		return connected_.empty() && !walk_.under_way() ? Progress::DONE : Progress::GOES_ON;
	}

	Answer answer() override {
		Answer answer;
		answer.fields = { { "is_known", is_known_ }, { "waits", count_ }, { "signals", signals_ }, { "looked_at", looked_at_ }, { "frames", frames_ },
			{ "process_frame", has_process_frame_ }, { "physics_frame", has_physics_frame_ } };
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
	/// A signal that has a connection, not read yet.
	struct Connected {
		std::uint64_t emitter = 0;
		godot::StringName signal;
	};
	static bool is_before(const Line &one, const Line &other) { return one.order < other.order; }

	void begin() {
		static const bool is_true_here = reader_.is_true_here();
		is_known_ = is_true_here;
		godot::SceneTree *tree = running_tree();
		if (!is_known_ || tree == nullptr) {
			return;
		}
		add_connected(*tree, class_signals(*tree));
		const godot::TypedArray<godot::Tween> tweens = tree->get_processed_tweens();
		for (std::int64_t index = 0; index < tweens.size(); ++index) {
			if (const godot::Ref<godot::Tween> tween = tweens[index]; tween.is_valid()) {
				add_connected(*tween.ptr(), class_signals(*tween.ptr()));
			}
		}
		walk_.begin();
	}

	void add_connected(const godot::Object &emitter, const Signals &signals) {
		for (const godot::StringName &signal : signals) {
			if (emitter.has_connections(signal)) {
				connected_.push_back({ emitter.get_instance_id(), signal });
			}
		}
	}

	/// Counts the waits for one signal and gives the connections that it read. An emitter that is gone has no waits.
	std::int64_t look_at(const Connected &connected) {
		godot::Object *emitter = godot::ObjectDB::get_instance(connected.emitter);
		if (emitter == nullptr) {
			return 0;
		}
		const Waits waits = reader_.read(*emitter, connected.signal);
		if (waits.count == 0) {
			return waits.connections;
		}
		count_ += waits.count;
		if (godot::Object::cast_to<godot::SceneTree>(emitter) != nullptr) {
			has_process_frame_ = has_process_frame_ || connected.signal == process_frame_;
			has_physics_frame_ = has_physics_frame_ || connected.signal == physics_frame_;
		}
		++signals_;
		if (first_.size() == MOST_NAMED) {
			const auto last = std::max_element(first_.begin(), first_.end(), is_before);
			if (last->order < waits.order) {
				return waits.connections;
			}
			first_.erase(last);
		}
		std::string text = name_of(*emitter) + ": " + utf8_of(godot::String(connected.signal));
		if (waits.count > 1) {
			text += " (" + std::to_string(waits.count) + " waits)";
		}
		first_.push_back({ waits.order, text + timer_note(*emitter) });
		return waits.connections;
	}

	static std::string name_of(const godot::Object &emitter) {
		if (const auto *node = godot::Object::cast_to<godot::Node>(&emitter)) {
			return path_text(*node);
		}
		return godot::Object::cast_to<godot::SceneTree>(&emitter) != nullptr ? "SceneTree" : "a tween";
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
	const godot::StringName process_frame_{ "process_frame" };
	const godot::StringName physics_frame_{ "physics_frame" };
	/// Something waits for the next frame. The list of the first signals may not have it.
	bool has_process_frame_ = false;
	bool has_physics_frame_ = false;
	bool has_begun_ = false;
	bool is_known_ = false;
	TreeWalk walk_;
	/// The signals of the last nodes. Empty before the walk goes on.
	std::vector<Connected> connected_;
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
