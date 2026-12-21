#pragma once

#include <cstdint>
#include <vector>

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>

namespace calibration {

/// The container churn, in C++: the checksum of container_churn.gd without its Variant containers. A bucket is a small
/// whole number, so the counts are a flat vector, and each kept bucket is folded as it is met, so the list of them is
/// never built. The vector is a member that keeps its room: only a call with more buckets than any before allocates.
class CalibrationContainerChurn : public godot::RefCounted {
	GDCLASS(CalibrationContainerChurn, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// The sum of bucket * count * count over the buckets, plus the ordered fold of the even keys' buckets. A key's
	/// bucket is key % `buckets`, which must be 1 or more.
	int64_t run(const godot::PackedInt64Array &keys, int64_t buckets);

private:
	/// The keys counted in each bucket. A negative key's bucket is negative, as in GDScript: bucket 0 is in the middle.
	std::vector<int64_t> counts_;
};

} // namespace calibration
