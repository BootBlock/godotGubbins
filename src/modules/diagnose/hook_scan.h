#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <vector>

#include <godot_cpp/classes/gd_script.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/object_id.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include "core/logic/rate_clock.h"
#include "core/tree_walk.h"
#include "modules/diagnose/logic/idle_hook.h"

namespace gubbins {

/// Finds the diagnostics that run for nothing: the nodes whose `_process` or `_physics_process` only prints while a
/// variable of the script allows it (`diagnose::log_hooks`), while the variable does not.
///
/// It walks the tree on the main thread once each `WALK_INTERVAL_USEC`, at most `WORK_PER_FRAME` a frame. It looks only
/// at the nodes that process, reads the source of each of their scripts once and again only when it changed, and reads
/// the variable, which runs no code of the game. It is made at the first hold and gone after the last: with no holder it
/// does no work, and holds no memory and no signal.
class HookScan : public godot::RefCounted {
	GDCLASS(HookScan, godot::RefCounted)

protected:
	static void _bind_methods() {}

public:
	/// The span from the start of one walk to the start of the next.
	static constexpr std::int64_t WALK_INTERVAL_USEC = 5'000'000;
	/// The most work of a frame, in nodes, and the characters of a script's source that count as a node where it is read,
	/// and where it is only compared with what was read before.
	static constexpr std::int64_t WORK_PER_FRAME = 512;
	static constexpr std::int64_t CHARACTERS_PER_NODE = 64;
	static constexpr std::int64_t COMPARED_PER_NODE = 1024;

	/// A function that ran for nothing, on how many nodes, as the last whole walk found it.
	struct IdleHook {
		/// "res://enemy.gd:41".
		godot::String where;
		std::size_t function = 0; ///< Its place in `diagnose::HOOKS`.
		godot::StringName flag;
		bool prints_when = true;
		std::int64_t nodes = 0;
	};

	~HookScan() override;

	/// Starts to walk at the first holder, from the next frame. The main thread, as is `release`.
	static void acquire();
	static void release();
	/// Drops it as the library unloads, whoever still holds it.
	static void shut_down();
	/// The scan of the holders, or null while there are none.
	static const HookScan *running() { return shared_.ptr(); }

	/// How many calls the last whole walk found that do nothing, one for each function of a node. NAN before a walk has
	/// ended, and where no script that it met has a source to read, as in an exported game.
	double count() const { return count_; }
	/// The functions behind `count`, the one on the most nodes first.
	const std::vector<IdleHook> &hooks() const { return hooks_; }

private:
	static constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();

	/// What one script says of one of `diagnose::HOOKS`.
	struct Hook {
		/// Whether the script declares it, so the engine never calls a base script's.
		bool declared = false;
		/// Its line, or 0 where it is not proven to only print.
		std::uint32_t line = 0;
		godot::StringName flag;
		bool prints_when = true;
		/// The nodes on which the walk under way found it to do nothing.
		std::int64_t idle_nodes = 0;
	};

	struct KnownScript {
		godot::String source;
		godot::String path;
		std::array<Hook, diagnose::HOOKS.size()> hooks;
		/// The walk that last met it.
		std::int64_t walk = 0;
	};

	void start();
	void stop();
	void on_process();
	/// Looks at one node, and returns the work it took to read and compare scripts.
	std::int64_t visit(const godot::Node &node);
	/// Counts the function `hook` of `node` where the script that declares it says that it does nothing now.
	std::int64_t count_hook(const godot::Node &node, const godot::Ref<godot::GDScript> &script, std::size_t hook);
	/// What `script` says, read again only where its source changed. Adds the work it took to `work`.
	KnownScript &known(const godot::Ref<godot::GDScript> &script, std::int64_t &work);
	static void read(KnownScript &script);
	/// Takes what the walk found, and forgets the scripts that it did not meet.
	void publish();

	static godot::Ref<HookScan> shared_;
	static std::int64_t holders_;

	TreeWalk walk_;
	logic::RateClock clock_{ WALK_INTERVAL_USEC };
	godot::ObjectID tree_id_;
	std::unordered_map<std::uint64_t, KnownScript> scripts_;
	std::int64_t walk_number_ = 0;
	std::vector<IdleHook> hooks_;
	double count_ = NOT_MEASURED;
};

} // namespace gubbins
