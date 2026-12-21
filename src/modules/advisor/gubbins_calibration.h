#pragma once

#include <vector>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "modules/advisor/logic/calibration.h"

namespace gubbins {

/// How many times faster each shape of work ran on each target than in GDScript, a text resource: what a rewrite's gain
/// is worked out from. Each of its `entries` is a dictionary: `shape` (a folder of the calibration pairs), `target`
/// (`gpu_compute`, `gpu_vertex`, `gpu_fragment` or `native_cpp`), `platform` (`OS.get_name()` in lower case), `low` and
/// `high` (the least and the most ratio measured), and `engine`, `measured_on` and `method`, which say where they come
/// from. An entry with a fault is left out, and listed by `get_problems`.
///
/// The shipped one, `addons/gubbins/advisor/calibration.tres`, holds none until the pairs are timed on a platform: the
/// advice then says that the gain is not yet measured, and never a number.
class GubbinsCalibration : public godot::Resource {
	GDCLASS(GubbinsCalibration, godot::Resource)

protected:
	static void _bind_methods();

public:
	void set_entries(const godot::TypedArray<godot::Dictionary> &entries);
	godot::TypedArray<godot::Dictionary> get_entries() const { return entries_; }
	/// Each entry left out, by its place from 1, and why.
	godot::PackedStringArray get_problems() const { return problems_; }

	/// The shipped calibration, or null where a build ships without it.
	static godot::Ref<GubbinsCalibration> shipped();

	/// Native: the entries with no fault.
	const std::vector<advisor::CalibrationEntry> &parsed() const { return parsed_; }

private:
	godot::TypedArray<godot::Dictionary> entries_;
	std::vector<advisor::CalibrationEntry> parsed_;
	godot::PackedStringArray problems_;
};

} // namespace gubbins
