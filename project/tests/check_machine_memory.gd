## The machine memory reader: an ask answers unknown until a reading taken on the worker pool has arrived, which it
## does within a few seconds, and the reading is the platform's.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const WAIT_LIMIT_MSEC := 5_000


func run(checks: Checks, tree: SceneTree) -> void:
	var started := Time.get_ticks_msec()
	while GubbinsMachineMemory.physical_bytes() == GubbinsMachineMemory.UNKNOWN:
		if Time.get_ticks_msec() - started > WAIT_LIMIT_MSEC:
			checks.fail("no reading arrived within %d ms" % WAIT_LIMIT_MSEC)
			return
		await tree.process_frame
	var physical := GubbinsMachineMemory.physical_bytes()
	checks.expect(physical > 0, "the physical memory is read")
	checks.expect_eq(physical, GubbinsMachineMemory.physical_now(), "the reading is the platform's")
	var free := GubbinsMachineMemory.physical_free_bytes()
	checks.expect(free > 0 and free < physical, "the free physical memory is within the physical memory")
	if OS.get_name() == "Windows":
		var commit_free := GubbinsMachineMemory.commit_free_bytes()
		checks.expect(commit_free > 0 and commit_free < GubbinsMachineMemory.commit_limit_bytes(),
				"the free commit memory is not the commit limit")
	checks.expect(GubbinsMachineMemory.read_at_usec() >= 0, "the reading says when it was taken")
	var taken := GubbinsMachineMemory.read_at_usec()
	checks.expect_eq(GubbinsMachineMemory.read_at_usec(), taken, "an ask within the interval keeps the reading")
