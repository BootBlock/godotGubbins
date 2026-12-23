#include "modules/diagnose/hook_scan.h"

#include <algorithm>
#include <string>

#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/variant.hpp>

#include "core/running_tree.h"
#include "core/text.h"

namespace gubbins {

namespace {

const char *const SIGNAL_PROCESS = "process_frame";

} // namespace

godot::Ref<HookScan> HookScan::shared_;
std::int64_t HookScan::holders_ = 0;

HookScan::~HookScan() {
	stop();
}

void HookScan::acquire() {
	if (holders_++ == 0) {
		shared_.instantiate();
		shared_->start();
	}
}

void HookScan::release() {
	if (holders_ > 0 && --holders_ == 0) {
		shared_.unref();
	}
}

void HookScan::shut_down() {
	shared_.unref();
	holders_ = 0;
}

void HookScan::start() {
	godot::SceneTree *tree = running_tree();
	ERR_FAIL_NULL_MSG(tree, "godotGubbins: there is no running SceneTree to look for idle diagnostics in.");
	tree->connect(SIGNAL_PROCESS, callable_mp(this, &HookScan::on_process));
	tree_id_ = godot::ObjectID(tree->get_instance_id());
}

void HookScan::stop() {
	if (godot::Object *tree = godot::ObjectDB::get_instance(tree_id_)) {
		tree->disconnect(SIGNAL_PROCESS, callable_mp(this, &HookScan::on_process));
	}
	tree_id_ = godot::ObjectID();
}

void HookScan::on_process() {
	if (!walk_.under_way()) {
		if (!clock_.due(static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec()))) {
			return;
		}
		++walk_number_;
		walk_.begin();
	}
	if (walk_.step(WORK_PER_FRAME, [this](const godot::Node &node) { return visit(node); })) {
		publish();
	}
}

std::int64_t HookScan::visit(const godot::Node &node) {
	const std::array<bool, diagnose::HOOKS.size()> runs{ node.is_processing(), node.is_physics_processing() };
	if ((!runs[0] && !runs[1]) || !node.can_process()) {
		return 0;
	}
	const godot::Ref<godot::GDScript> script = node.get_script();
	std::int64_t work = 0;
	for (std::size_t hook = 0; hook < runs.size(); ++hook) {
		if (runs[hook]) {
			work += count_hook(node, script, hook);
		}
	}
	return work;
}

std::int64_t HookScan::count_hook(
		const godot::Node &node, const godot::Ref<godot::GDScript> &script, std::size_t hook) {
	std::int64_t work = 0;
	// The engine calls the function of the most derived script that declares it, and no other.
	for (godot::Ref<godot::GDScript> at = script; at.is_valid(); at = at->get_base_script()) {
		KnownScript &script_read = known(at, work);
		Hook &found = script_read.hooks[hook];
		if (script_read.source.is_empty() || found.declared) {
			if (found.line > 0 && node.get(found.flag).booleanize() != found.prints_when) {
				++found.idle_nodes;
			}
			break;
		}
	}
	return work;
}

HookScan::KnownScript &HookScan::known(const godot::Ref<godot::GDScript> &script, std::int64_t &work) {
	const auto [entry, is_new] = scripts_.try_emplace(script->get_instance_id());
	KnownScript &found = entry->second;
	if (found.walk == walk_number_) {
		return found;
	}
	found.walk = walk_number_;
	const godot::String source = script->get_source_code();
	if (is_new || source != found.source) {
		found.source = source;
		found.path = script->get_path();
		read(found);
		work += source.length() / CHARACTERS_PER_NODE;
	} else {
		work += source.length() / COMPARED_PER_NODE;
	}
	for (Hook &hook : found.hooks) {
		hook.idle_nodes = 0;
	}
	return found;
}

void HookScan::read(KnownScript &script) {
	script.hooks = {};
	const std::string source = utf8_of(script.source);
	const logic::ScriptText text = logic::read_gdscript(source);
	for (std::size_t hook = 0; hook < script.hooks.size(); ++hook) {
		script.hooks[hook].declared = diagnose::may_declare(text, diagnose::HOOKS[hook]);
	}
	for (const diagnose::LogHook &log_hook : diagnose::log_hooks(text)) {
		const auto place = std::find(diagnose::HOOKS.begin(), diagnose::HOOKS.end(), log_hook.function);
		Hook &hook = script.hooks[static_cast<std::size_t>(place - diagnose::HOOKS.begin())];
		hook.line = log_hook.line;
		hook.flag = godot::StringName(string_of(log_hook.flag));
		hook.prints_when = log_hook.prints_when;
	}
}

void HookScan::publish() {
	std::erase_if(scripts_, [this](const auto &entry) { return entry.second.walk != walk_number_; });
	hooks_.clear();
	std::int64_t calls = 0;
	bool any_source = scripts_.empty();
	for (const auto &[id, script] : scripts_) {
		any_source = any_source || !script.source.is_empty();
		for (std::size_t function = 0; function < script.hooks.size(); ++function) {
			const Hook &hook = script.hooks[function];
			if (hook.idle_nodes > 0) {
				calls += hook.idle_nodes;
				hooks_.push_back({ script.path + godot::String(":") + godot::String::num_int64(hook.line), function,
						hook.flag, hook.prints_when, hook.idle_nodes });
			}
		}
	}
	std::sort(hooks_.begin(), hooks_.end(), [](const IdleHook &left, const IdleHook &right) {
		return left.nodes != right.nodes ? left.nodes > right.nodes : left.where < right.where;
	});
	count_ = any_source ? static_cast<double>(calls) : NOT_MEASURED;
}

} // namespace gubbins
