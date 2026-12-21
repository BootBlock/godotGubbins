#[compute]
#version 450

// The arithmetic loop, as a compute shader: one invocation a value evaluates the polynomial (Horner's rule) and writes
// the length of (polynomial, 1). The CPU reads the terms back and sums them. The floats are 32-bit, where GDScript's
// are 64-bit, so the sum agrees with the other versions only to that precision.

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

layout(set = 0, binding = 0, std430) restrict readonly buffer Values {
	float values[];
};

// Highest power first.
layout(set = 0, binding = 1, std430) restrict readonly buffer Coefficients {
	float coefficients[];
};

layout(set = 0, binding = 2, std430) restrict writeonly buffer Terms {
	float terms[];
};

layout(push_constant, std430) uniform Parameters {
	uint value_count;
	uint coefficient_count;
	uint pad_0;
	uint pad_1;
}
parameters;

void main() {
	uint index = gl_GlobalInvocationID.x;
	if (index >= parameters.value_count) {
		return;
	}
	float value = values[index];
	float polynomial = 0.0;
	for (uint term = 0u; term < parameters.coefficient_count; ++term) {
		polynomial = polynomial * value + coefficients[term];
	}
	terms[index] = sqrt(polynomial * polynomial + 1.0);
}
