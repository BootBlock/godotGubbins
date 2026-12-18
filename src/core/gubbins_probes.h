#pragma once

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/rid.hpp>

#include "core/gubbins_census.h"
#include "core/gubbins_sampler.h"
#include "core/logic/probe_counts.h"

namespace gubbins {

/// The one owner of every measurement that costs something of its own while it is on: the sampler (four signal hooks
/// a frame), each viewport's render-time measurement (CPU and GPU timestamp queries every frame it draws) and the
/// census of the scene tree (a walk of every node at 0.5 Hz).
///
/// Each is reference-counted: the first acquire turns it on and the last matching release turns it off, so two holders
/// never turn one off under each other, and a holder that lets go leaves nothing running behind it. Nothing else in the
/// suite turns a probe on.
///
/// A game holds one, `get_shared()`; a test makes its own with `new()`.
class GubbinsProbes : public godot::RefCounted {
	GDCLASS(GubbinsProbes, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	GubbinsProbes();
	~GubbinsProbes() override;

	/// The game's one set of probes, made on first use.
	static godot::Ref<GubbinsProbes> get_shared();
	/// Lets the shared set go, turning off every probe it still holds on; the library calls it as it unloads.
	static void free_shared();

	/// Holds the sampler, connecting it to the frame signals if this is its first holder, and returns it.
	godot::Ref<GubbinsSampler> acquire_sampler();
	/// Lets go of the sampler; the last holder disconnects it and clears its figures.
	void release_sampler();
	bool is_sampler_on() const { return sampler_holders_.on(); }

	/// Holds the render-time measurement of `viewport`, turning it on if this is its first holder.
	void acquire_render_time(const godot::RID &viewport);
	/// Lets go of the render-time measurement of `viewport`; the last holder turns it off.
	void release_render_time(const godot::RID &viewport);
	bool is_render_time_on(const godot::RID &viewport) const;
	/// How many viewports have their render time measured.
	int64_t get_render_time_viewport_count() const;

	/// Holds the census of the scene tree, starting its walks if this is its first holder, and returns it.
	godot::Ref<GubbinsCensus> acquire_census();
	/// Lets go of the census; the last holder stops its walks and clears its counts.
	void release_census();
	bool is_census_on() const { return census_holders_.on(); }

	/// A number that moves whenever a probe is turned on or off, so a reader rebuilds what it shows of them only then.
	int64_t get_revision() const { return revision_; }
	/// Whether any probe is on.
	bool is_any_on() const;

private:
	void turn_everything_off();

	static godot::Ref<GubbinsProbes> shared_;

	godot::Ref<GubbinsSampler> sampler_;
	logic::ProbeCount sampler_holders_;
	logic::KeyedProbeCounts<godot::RID> render_time_holders_;
	godot::Ref<GubbinsCensus> census_;
	logic::ProbeCount census_holders_;
	int64_t revision_ = 0;
};

} // namespace gubbins
