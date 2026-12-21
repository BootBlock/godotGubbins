#[compute]
#version 450

// The container churn, as a compute shader: one invocation a key counts it in its bucket with an atomic add and writes
// the bucket out. The CPU clears the counts before the dispatch, reads both buffers back, weighs the counts and folds
// the even keys' buckets: the fold depends on the order of the keys, so it cannot run in parallel. The keys are from 0
// to 2^31 - 1, so 32 bits hold them.

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

layout(set = 0, binding = 0, std430) restrict readonly buffer Keys {
	uint keys[];
};

layout(set = 0, binding = 1, std430) restrict buffer Counts {
	uint counts[];
};

layout(set = 0, binding = 2, std430) restrict writeonly buffer KeyBuckets {
	uint key_buckets[];
};

layout(push_constant, std430) uniform Parameters {
	uint key_count;
	uint bucket_count;
	uint pad_0;
	uint pad_1;
}
parameters;

void main() {
	uint index = gl_GlobalInvocationID.x;
	if (index >= parameters.key_count) {
		return;
	}
	uint bucket = keys[index] % parameters.bucket_count;
	atomicAdd(counts[bucket], 1u);
	key_buckets[index] = bucket;
}
