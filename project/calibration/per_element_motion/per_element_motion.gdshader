// The per-element motion, as a vertex shader for a MultiMesh: the motion as a function of time, so nothing is written
// an element a frame. The instance transform holds the start position (with no turn and no scale), and the instance's
// custom data holds the start velocity. The CPU sets `elapsed` only.
//
// A vertex shader keeps no state, so this is the continuous form of the stepped motion, and it differs from it: the
// result is close to the steps' result, and an element that reaches the floor stays on it, because a bounce depends on
// the steps before it.
shader_type spatial;

uniform vec3 acceleration = vec3(0.0, -9.81, 0.0);
// The share of the speed lost a second: -log(damping) / delta. The default is that of a damping of 0.995 at 60 steps a
// second.
uniform float damping_rate : hint_range(0.001, 10.0) = 0.30075;
// The seconds since the start of the motion.
uniform float elapsed = 0.0;

void vertex() {
	vec3 start_velocity = INSTANCE_CUSTOM.xyz;
	vec3 final_velocity = acceleration / damping_rate;
	float decayed = 1.0 - exp(-damping_rate * elapsed);
	vec3 offset = final_velocity * elapsed + (start_velocity - final_velocity) * (decayed / damping_rate);
	offset.y = max(offset.y, -MODEL_MATRIX[3].y);
	VERTEX += offset;
}
