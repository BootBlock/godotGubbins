#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/object_id.hpp>

#include "core/logic/id_set.h"
#include "core/logic/rate_clock.h"

namespace gubbins {

/// A census of the scene tree: counts of nodes no engine monitor gives (the nodes that process each frame, the lights
/// that cast shadows, the voxel GI volumes), taken by a walk of the whole tree once each `WALK_INTERVAL_USEC`.
///
/// It is reached only through `GubbinsProbes.acquire_census`: it walks while at least one holder keeps it and does no
/// work otherwise. A walk is spread over frames, at most `NODES_PER_FRAME` nodes a frame, so a large tree never costs
/// one frame the whole walk; its counts are published when it ends, so a reader always sees one whole walk's counts.
/// A node added, removed or moved while a walk is under way may be counted or missed by that walk, never twice: the
/// walk keeps the ids it has visited (in a set it clears and reuses, so a walk allocates only when the tree has grown
/// past every walk before it) and passes over a node no longer in the tree.
class GubbinsCensus : public godot::RefCounted {
	GDCLASS(GubbinsCensus, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// What it counts, each of the nodes inside the tree.
	enum Count {
		COUNT_PROCESSING, ///< Nodes whose process or physics process runs (on, and not paused or disabled).
		COUNT_PHYSICS_PROCESSING, ///< Nodes whose physics process runs.
		COUNT_SHADOW_LIGHTS, ///< `Light3D` nodes visible in the tree with their shadow on.
		COUNT_VOXEL_GI, ///< `VoxelGI` nodes visible in the tree.
		COUNT_MAX,
	};

	/// The span from the start of one walk to the start of the next (the walk rate, 0.5 Hz), and the most nodes a frame
	/// visits.
	static constexpr int64_t WALK_INTERVAL_USEC = 2'000'000;
	static constexpr int64_t NODES_PER_FRAME = 512;

	GubbinsCensus();
	~GubbinsCensus() override;

	/// Whether it is walking at its rate (held).
	bool is_running() const { return running_; }
	/// The count of `count` from the last whole walk, or -1 before the first walk has ended.
	int64_t get_count(Count count) const;
	/// How many walks have ended since it was last cleared.
	int64_t get_walks() const { return walks_; }
	/// Walks the whole tree now, in one go, and publishes its counts (a tool's or a check's reading on demand).
	void walk_now();

	/// Native reader: the count of `count` as a figure reads it, NAN before the first walk has ended.
	double count(Count count) const;

private:
	friend class GubbinsProbes;

	/// Starts walking at its rate, the first walk at the next frame, or does nothing when there is no scene tree.
	void start();
	/// Stops walking and forgets every count and the walk under way.
	void stop();

	void on_process();
	/// Starts a walk at the tree's root.
	void begin_walk();
	/// Visits up to `budget` nodes of the walk under way, and publishes its counts when it ends.
	void step(int64_t budget);

	std::array<int64_t, COUNT_MAX> published_{};
	std::array<int64_t, COUNT_MAX> counting_{};
	/// The nodes still to visit, by id, so a node freed while a walk is under way is passed over, never touched.
	std::vector<godot::ObjectID> pending_;
	/// The nodes the walk under way has visited.
	logic::IdSet visited_;
	logic::RateClock clock_{ WALK_INTERVAL_USEC };
	godot::ObjectID tree_id_;
	int64_t walks_ = 0;
	bool walking_ = false;
	bool running_ = false;
};

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsCensus::Count);
