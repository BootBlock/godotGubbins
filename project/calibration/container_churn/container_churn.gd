## The container churn, in GDScript: a Dictionary of counts a bucket and an Array of the even keys' buckets, both built
## afresh each call, then folded into one checksum. Variant containers grown in a loop, the shape that boxes every
## value. The native version is CalibrationContainerChurn.
extends RefCounted

## The modulus of the ordered fold (2^31 - 1, a prime).
const MODULUS := 2_147_483_647
const FOLD_FACTOR := 31


## The checksum: the sum of bucket * count * count over the buckets, plus the ordered fold of the even keys' buckets.
func run(keys: PackedInt64Array, buckets: int) -> int:
	var counts := {}
	var kept: Array[int] = []
	for key: int in keys:
		var bucket := key % buckets
		counts[bucket] = counts.get(bucket, 0) + 1
		if (key & 1) == 0:
			kept.append(bucket)
	var weighted := 0
	for bucket: int in counts:
		var count: int = counts[bucket]
		weighted += bucket * count * count
	var fold := 0
	for bucket in kept:
		fold = (fold * FOLD_FACTOR + bucket) % MODULUS
	return weighted + fold
