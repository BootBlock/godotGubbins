#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/packed_float64_array.hpp>

namespace calibration {

/// The arithmetic loop, in C++: the polynomial of arithmetic_loop.gd at every value, with the same operations in the
/// same order, so the two results agree to the last bits. The loop reads the packed arrays through their raw pointers:
/// it makes no engine call and allocates nothing.
class CalibrationArithmeticLoop : public godot::RefCounted {
	GDCLASS(CalibrationArithmeticLoop, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// The sum, over `values`, of sqrt(p * p + 1), where p is the polynomial of `coefficients` (highest power first)
	/// at the value.
	double run(const godot::PackedFloat64Array &values, const godot::PackedFloat64Array &coefficients) const;
};

} // namespace calibration
