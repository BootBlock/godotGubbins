#pragma once

#include <algorithm>
#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/core/gdvirtual.gen.inc>
#include <godot_cpp/variant/packed_float64_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/logic/probe_counts.h"
#include "core/logic/rate_clock.h"

namespace gubbins {

/// One row a source declares: what it measures, how it is labelled, its unit and the budget it is banded by.
class GubbinsRowSpec : public godot::Resource {
	GDCLASS(GubbinsRowSpec, godot::Resource)

protected:
	static void _bind_methods();

public:
	/// The unit a row's value is in, which decides how it is written.
	enum Unit {
		UNIT_NONE,
		UNIT_MILLISECONDS,
		UNIT_COUNT,
		UNIT_BYTES,
		UNIT_PERCENT,
		UNIT_FRAMES_PER_SECOND,
	};

	/// The part of the main thread's work a row's milliseconds are spent inside, so "Bound by" can name the row where
	/// it is most of that part (a world streamer's time inside the process step, say). The same order and meaning as
	/// `logic::FramePart`.
	enum FramePart {
		FRAME_PART_NONE,
		FRAME_PART_PHYSICS,
		FRAME_PART_PROCESS,
		FRAME_PART_DRAW,
	};

	void set_id(const godot::StringName &id) { id_ = id; }
	godot::StringName get_id() const { return id_; }
	void set_label_key(const godot::StringName &key) { label_key_ = key; }
	godot::StringName get_label_key() const { return label_key_; }
	void set_tooltip_key(const godot::StringName &key) { tooltip_key_ = key; }
	godot::StringName get_tooltip_key() const { return tooltip_key_; }
	void set_unit(Unit unit) { unit_ = unit; }
	Unit get_unit() const { return unit_; }
	void set_precision(int32_t digits) { precision_ = digits; }
	int32_t get_precision() const { return precision_; }
	void set_budget_figure(const godot::StringName &figure) { budget_figure_ = figure; }
	godot::StringName get_budget_figure() const { return budget_figure_; }
	/// Where the row's value is spent (a millisecond row only; NONE for any other).
	void set_frame_part(FramePart part) { frame_part_ = part; }
	FramePart get_frame_part() const { return frame_part_; }

private:
	godot::StringName id_;
	godot::StringName label_key_;
	godot::StringName tooltip_key_;
	Unit unit_ = UNIT_NONE;
	int32_t precision_ = 1;
	// The figure `GubbinsHost.budget` bands the value by, or empty for none.
	godot::StringName budget_figure_;
	FramePart frame_part_ = FRAME_PART_NONE;
};

/// A game's own rows: a script extends it, declares its rows once (`_get_rows`) and answers `_sample` with one value
/// a row, in the declared order. The suite polls it at its declared rate and only while it is shown, so a source no
/// one looks at costs nothing.
class GubbinsSource : public godot::RefCounted {
	GDCLASS(GubbinsSource, godot::RefCounted)

protected:
	static void _bind_methods();

	GDVIRTUAL0RC(godot::TypedArray<GubbinsRowSpec>, _get_rows)
	GDVIRTUAL0RC(double, _get_rate_hz)
	GDVIRTUAL1R(godot::PackedFloat64Array, _sample, int64_t)
	GDVIRTUAL0(_shown)
	GDVIRTUAL0(_hidden)

public:
	/// The rate a source samples at when it declares none.
	static constexpr double DEFAULT_RATE_HZ = 2.0;

	/// The rows it declares, asked once and kept.
	godot::TypedArray<GubbinsRowSpec> get_rows();
	/// The rate it samples at, in samples a second, asked once and kept.
	double get_rate_hz();
	/// The time between two samples, in microseconds: its rate's interval.
	int64_t get_interval_usec();

	/// Holds it shown: the first holder shows it (`_shown`), and each holder lets go with `release_shown`; the last one
	/// hides it (`_hidden`). A hidden source is never sampled, and two views that show it never hide it under each other.
	void acquire_shown();
	void release_shown();
	bool is_shown() const { return shown_holders_.on(); }

	/// Samples it when it is shown and a sample is due at its rate (`logic::RateClock`), and returns true when it did.
	bool poll(int64_t now_usec);

	/// The last values sampled, one a row (NAN before the first sample).
	godot::PackedFloat64Array get_values() const { return values_; }
	/// Native code's read of the last values, without a copy.
	const godot::PackedFloat64Array &values() const { return values_; }
	/// How many times it has been sampled.
	int64_t get_sample_count() const { return sample_count_; }

private:
	void declare();

	godot::TypedArray<GubbinsRowSpec> rows_;
	godot::PackedFloat64Array values_;
	double rate_hz_ = DEFAULT_RATE_HZ;
	logic::RateClock clock_{ 0 };
	int64_t sample_count_ = 0;
	logic::ProbeCount shown_holders_;
	bool declared_ = false;
};

/// Adds `source` to `sources` unless it is null or already there: how every reader keeps the sources it shows and
/// polls, each once however many of its figures read it.
inline void add_source_once(
		std::vector<godot::Ref<GubbinsSource>> &sources, const godot::Ref<GubbinsSource> &source) {
	if (source.is_valid() && std::find(sources.begin(), sources.end(), source) == sources.end()) {
		sources.push_back(source);
	}
}

} // namespace gubbins

VARIANT_ENUM_CAST(gubbins::GubbinsRowSpec::Unit);
VARIANT_ENUM_CAST(gubbins::GubbinsRowSpec::FramePart);
