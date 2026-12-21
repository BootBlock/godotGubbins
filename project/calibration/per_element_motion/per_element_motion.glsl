#[compute]
#version 450

// The per-element motion, as a compute shader: one invocation an element, one dispatch a step, with a barrier between
// two dispatches. The positions and the velocities stay on the GPU between the steps, so only the last positions are
// read back, or none where a MultiMesh draws from them.

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

// Four floats an element, as std430 lays out an array of three-part vectors: the fourth is not used.
layout(set = 0, binding = 0, std430) restrict buffer Positions {
	vec4 positions[];
};

layout(set = 0, binding = 1, std430) restrict buffer Velocities {
	vec4 velocities[];
};

layout(push_constant, std430) uniform Parameters {
	// The acceleration, and the damping in w.
	vec4 acceleration_damping;
	float step_seconds;
	uint element_count;
	uint pad_0;
	uint pad_1;
}
parameters;

void main() {
	uint index = gl_GlobalInvocationID.x;
	if (index >= parameters.element_count) {
		return;
	}
	vec3 velocity = velocities[index].xyz;
	velocity += parameters.acceleration_damping.xyz * parameters.step_seconds;
	velocity *= parameters.acceleration_damping.w;
	vec3 position = positions[index].xyz + velocity * parameters.step_seconds;
	if (position.y < 0.0) {
		position.y = -position.y;
		velocity.y = -velocity.y;
	}
	positions[index].xyz = position;
	velocities[index].xyz = velocity;
}
