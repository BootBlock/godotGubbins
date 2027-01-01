#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "core/logic/trigger_program.h"

namespace gubbins {

class GubbinsSampler;

/// Where a diagnosis reads its metrics: it gives each metric id a slot as the rules compile (`resolve`), then fills
/// every slot once a diagnose window (`read`). The live metrics (`LiveMetrics`) read the figure catalogue; a scripted
/// source (`GubbinsScriptedMetrics`) answers what a test sets, so the rules run end to end with no scene.
class MetricFeed : public trigger::MetricResolver {
public:
	/// Forgets every slot, before the rules compile again.
	virtual void clear_slots() = 0;
	/// How many slots the rules compiled over.
	virtual std::size_t slot_count() const = 0;
	/// The id of the metric in `slot`.
	virtual std::string slot_id(std::uint32_t slot) const = 0;
	/// Holds what reading the slots needs (probes, the sampler, sources), or lets go of it all.
	virtual void hold(bool held) = 0;
	/// Each frame while held: takes the samples a window mean needs, at their own rate.
	virtual void tick(std::int64_t now_usec) = 0;
	/// Writes every slot's value over the window that ends at `now_usec` into `values` (one a slot, NAN for one not
	/// measured), and starts the next window.
	virtual void read(std::span<double> values, std::int64_t now_usec) = 0;
	/// The "Bound by" verdict now, as a finding raised now captures it, or empty where the feed reads none.
	virtual godot::String verdict() const { return godot::String(); }
	/// The sampler of the frames while the feed holds it, else null.
	virtual const GubbinsSampler *sampler() const { return nullptr; }
	/// A line for each place in the project that the figures `ids` come from now, as a finding raised now captures them,
	/// or none where the feed knows none.
	virtual godot::PackedStringArray places(const godot::PackedStringArray & /*ids*/) const { return {}; }

protected:
	~MetricFeed() override = default;
};

} // namespace gubbins
