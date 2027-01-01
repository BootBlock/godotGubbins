## Has one of each thing that a reload loses for ever. It is loaded, and nothing uses it.
extends RefCounted

signal done

var on_done := func() -> void: print("done")


func wait_long() -> void:
	await done


func work() -> void:
	WorkerThreadPool.add_task(wait_long)
