## The scripted scenes that prove the core rule pack: one scene a rule, each the smallest cause that crosses its rule's
## threshold, and a clean scene that crosses none. A scene is a proof, never a stress test.
##
## A proof whose rule reads only counts and settings runs headless in the checks (`tests/check_diagnose_scenes.gd`),
## where it is deterministic; one whose rule reads a time or a figure of the GPU runs windowed, for a short fixed time,
## in `run_proofs.gd`, the deferred measurement of a release.
extends RefCounted

## The clean scene, which no rule may fire on.
const CLEAN := "res://diagnose/clean.tscn"
## The budgets the windowed proofs run against: the shipped budgets with every time budget tightened, so the modest
## scenes cross them on any desktop and the clean scene stays far below them.
const PROOF_BUDGETS := "res://diagnose/proof_budgets.tres"

## Each proof: its scene, the rules it must fire, whether it runs headless (its rules read only counts and settings),
## and the seconds a windowed run gives it (past its rule's sustain window, and past the walk of the tree and the
## "Bound by" verdict where its rule reads them).
const PROOFS: Array[Dictionary] = [
	{"scene": "res://diagnose/script_heavy.tscn", "fires": ["CPU-SCRIPT-001"], "headless": false, "seconds": 8.0},
	{"scene": "res://diagnose/nodes_processing.tscn", "fires": ["CPU-NODES-001"], "headless": true, "seconds": 8.0},
	{"scene": "res://diagnose/pipeline_compiles.tscn", "fires": ["GPU-COMPILE-001"], "headless": false, "seconds": 8.0},
	{"scene": "res://diagnose/draw_calls.tscn", "fires": ["CPU-DRAWCALLS-001"], "headless": false, "seconds": 10.0},
	{"scene": "res://diagnose/shadows.tscn", "fires": ["GPU-SHADOW-001"], "headless": false, "seconds": 8.0},
	{"scene": "res://diagnose/overdraw.tscn", "fires": ["GPU-FILL-001"], "headless": false, "seconds": 8.0},
	{"scene": "res://diagnose/global_illumination.tscn", "fires": ["GPU-GI-001"], "headless": false, "seconds": 10.0},
	{"scene": "res://diagnose/physics_jitter.tscn", "fires": ["PHYS-JITTER-001"], "headless": true, "seconds": 8.0},
	{"scene": "res://diagnose/physics_cost.tscn", "fires": ["PHYS-COST-001"], "headless": false, "seconds": 8.0},
	{"scene": "res://diagnose/leak.tscn", "fires": ["MEM-LEAK-001"], "headless": true, "seconds": 30.0},
]

## The seconds the clean scene runs: as long as the slowest proof, so every rule had the time to fire.
const CLEAN_SECONDS := 30.0


## The rules the proofs fire, headless ones only when `headless`, in the order of PROOFS.
static func rule_ids(headless: bool) -> PackedStringArray:
	var ids := PackedStringArray()
	for proof: Dictionary in PROOFS:
		if proof["headless"] or not headless:
			ids.append_array(PackedStringArray(proof["fires"]))
	return ids


## The verdict of one scene's run: the rules it had to fire and did not (`missed`), and the rules it fired that it had
## not to (`false_fires`), each once, in its own order. A scene passes when both are empty.
static func verdict(fires: PackedStringArray, fired: PackedStringArray) -> Dictionary:
	var missed := PackedStringArray()
	for id in fires:
		if not fired.has(id):
			missed.append(id)
	var false_fires := PackedStringArray()
	for id in fired:
		if not fires.has(id) and not false_fires.has(id):
			false_fires.append(id)
	return {"missed": missed, "false_fires": false_fires, "passed": missed.is_empty() and false_fires.is_empty()}
