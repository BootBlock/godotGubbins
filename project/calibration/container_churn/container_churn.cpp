#include "container_churn/container_churn.h"

#include <cstddef>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>

namespace calibration {

namespace {

/// The modulus and the factor of the ordered fold, as in container_churn.gd.
constexpr int64_t MODULUS = 2147483647;
constexpr int64_t FOLD_FACTOR = 31;

} // namespace

void CalibrationContainerChurn::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("run", "keys", "buckets"), &CalibrationContainerChurn::run);
}

int64_t CalibrationContainerChurn::run(const godot::PackedInt64Array &keys, int64_t buckets) {
	ERR_FAIL_COND_V_MSG(buckets < 1, 0, "CalibrationContainerChurn.run: the bucket count must be 1 or more.");
	const int64_t last_bucket = buckets - 1;
	counts_.assign(static_cast<size_t>(last_bucket) * 2 + 1, 0);

	const int64_t *key_data = keys.ptr();
	const int64_t key_count = keys.size();
	int64_t fold = 0;
	for (int64_t index = 0; index < key_count; ++index) {
		const int64_t key = key_data[index];
		const int64_t bucket = key % buckets;
		++counts_[static_cast<size_t>(bucket + last_bucket)];
		if ((key & 1) == 0) {
			fold = (fold * FOLD_FACTOR + bucket) % MODULUS;
		}
	}

	int64_t weighted = 0;
	for (int64_t bucket = -last_bucket; bucket <= last_bucket; ++bucket) {
		const int64_t count = counts_[static_cast<size_t>(bucket + last_bucket)];
		weighted += bucket * count * count;
	}
	return weighted + fold;
}

} // namespace calibration
