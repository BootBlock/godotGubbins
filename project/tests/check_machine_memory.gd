## The machine memory reader: an ask answers unknown until a reading taken on the worker pool has arrived, which it
## does within a few seconds, and the reading is the platform's.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const Proofs := preload("res://diagnose/proofs.gd")


func run(checks: Checks, tree: SceneTree) -> void:
	if not await Checks.memory_read(checks, tree):
		return
	var physical := GubbinsMachineMemory.physical_bytes()
	checks.expect(physical > 0, "the physical memory is read")
	checks.expect_eq(physical, GubbinsMachineMemory.physical_now(), "the reading is the platform's")
	var free := GubbinsMachineMemory.physical_free_bytes()
	checks.expect(free > 0 and free < physical, "the free physical memory is within the physical memory")
	if OS.get_name() == "Windows":
		var commit_free := GubbinsMachineMemory.commit_free_bytes()
		checks.expect(commit_free > 0 and commit_free < GubbinsMachineMemory.commit_limit_bytes(),
				"the free commit memory is not the commit limit")
		if not GubbinsModules.is_enabled("diagnose"):
			return
		var figures := Proofs.figures_now(PackedStringArray(["machine_commit_free", "machine_commit_limit"]))
		checks.expect(figures["machine_commit_free"] < figures["machine_commit_limit"], "and so are the figures (%s)" % figures)
	checks.expect(GubbinsMachineMemory.read_at_usec() >= 0, "the reading says when it was taken")
	var taken := GubbinsMachineMemory.read_at_usec()
	checks.expect_eq(GubbinsMachineMemory.read_at_usec(), taken, "an ask within the interval keeps the reading")
