#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/logic/run_stats.h"

namespace gubbins {

/// Every frame of a bounded run and what they come to (a benchmark, a fly-through, a runtime guard). See
/// `logic::RunStats` for the rank rule and the exactness of its figures.
class GubbinsRunStats : public godot::RefCounted {
	GDCLASS(GubbinsRunStats, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	void reserve(int64_t frames);
	void add(double ms);
	void clear();
	int64_t count() const;
	double total() const;
	double mean() const;
	double percentile(double share) const;
	double median() const;
	double worst() const;
	double best() const;
	godot::String describe() const;
	godot::PackedFloat32Array get_times() const;
	static double percentile_of(const godot::PackedFloat32Array &ordered, double share);

	/// The run, for native code that feeds or reads it without a call through the binding.
	logic::RunStats &run() { return run_; }
	const logic::RunStats &run() const { return run_; }

private:
	logic::RunStats run_;
};

} // namespace gubbins
