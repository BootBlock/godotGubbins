## A script that nothing loads, which begins a scope of the name that `check_advisor.gd` measures. The advisor must
## neither load it nor take it for the script that ran.
extends RefCounted


func work(numbers: PackedFloat32Array) -> void:
	GubbinsScope.begin(&"check.advisor_inner")
	for index in numbers.size():
		numbers[index] = sqrt(numbers[index])
	GubbinsScope.end()
