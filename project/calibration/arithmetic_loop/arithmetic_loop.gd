## The arithmetic loop, in GDScript: a polynomial evaluated at every value (Horner's rule), and the sum of the length
## of (polynomial, 1) at each. Pure arithmetic over numbers, the shape the interpreter slows down most. Statically
## typed, so a measured ratio is the port's, not the typing fix's. The native version is CalibrationArithmeticLoop.
extends RefCounted


func run(values: PackedFloat64Array, coefficients: PackedFloat64Array) -> float:
	var total := 0.0
	for value: float in values:
		var polynomial := 0.0
		for coefficient: float in coefficients:
			polynomial = polynomial * value + coefficient
		total += sqrt(polynomial * polynomial + 1.0)
	return total
