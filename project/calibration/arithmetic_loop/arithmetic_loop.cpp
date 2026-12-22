#include "arithmetic_loop/arithmetic_loop.h"

#include <cmath>
#include <cstdint>

#include <godot_cpp/core/class_db.hpp>

namespace calibration {

void CalibrationArithmeticLoop::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("run", "values", "coefficients"), &CalibrationArithmeticLoop::run);
}

double CalibrationArithmeticLoop::run(
		const godot::PackedFloat64Array &values, const godot::PackedFloat64Array &coefficients) const {
	// One call through the binding for each array, before the loop; an empty array gives a null pointer and no pass.
	const double *value_data = values.ptr();
	const double *coefficient_data = coefficients.ptr();
	const int64_t value_count = values.size();
	const int64_t coefficient_count = coefficients.size();
	double total = 0.0;
	for (int64_t index = 0; index < value_count; ++index) {
		const double value = value_data[index];
		double polynomial = 0.0;
		for (int64_t term = 0; term < coefficient_count; ++term) {
			polynomial = polynomial * value + coefficient_data[term];
		}
		total += std::sqrt(polynomial * polynomial + 1.0);
	}
	return total;
}

} // namespace calibration
