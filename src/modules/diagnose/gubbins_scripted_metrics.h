#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include "modules/diagnose/metric_feed.h"

namespace gubbins {

/// Metrics a script sets, for a diagnosis to read in place of the live ones (`GubbinsDiagnosis.metrics`): a check or a
/// tool feeds the rules values of its own, with no scene, no probe and no frame. A metric id it has a value for when
/// the rules load exists; any other is unknown, as an id the catalogue does not know would be. A value that is not a
/// number reads as unmeasured (NAN).
class GubbinsScriptedMetrics : public godot::RefCounted, public MetricFeed {
	GDCLASS(GubbinsScriptedMetrics, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// Sets the value of the metric `id`.
	void set_value(const godot::String &id, double value);
	double get_value(const godot::String &id) const;
	/// Every value, by metric id (a `String` or a `StringName` key, kept as a `String`).
	void set_values(const godot::Dictionary &values);
	godot::Dictionary get_values() const { return values_; }
	/// The "Bound by" verdict a finding raised over these metrics captures.
	void set_verdict(const godot::String &verdict) { verdict_ = verdict; }
	godot::String get_verdict() const { return verdict_; }
	/// The places a finding raised over these metrics captures.
	void set_places(const godot::PackedStringArray &places) { places_ = places; }
	godot::PackedStringArray get_places() const { return places_; }

	std::optional<std::uint32_t> resolve(std::string_view id) override;
	void clear_slots() override { slots_.clear(); }
	std::size_t slot_count() const override { return slots_.size(); }
	std::string slot_id(std::uint32_t slot) const override;
	void read(std::span<double> values, std::int64_t now_usec) override;
	godot::String verdict() const override { return verdict_; }
	godot::PackedStringArray places(const godot::PackedStringArray & /*ids*/) const override { return places_; }

private:
	// Scripted values need nothing held and no sampling between windows: these are the feed's, never the class's own.
	void hold(bool /*held*/) override {}
	void tick(std::int64_t /*now_usec*/) override {}

	godot::Dictionary values_;
	godot::String verdict_;
	godot::PackedStringArray places_;
	/// The id of each slot, as a key of `values_`.
	std::vector<godot::String> slots_;
};

} // namespace gubbins
