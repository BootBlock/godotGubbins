## The broken sample scene (res://broken/coin_field.tscn), headless, through the real path a developer takes: the scene
## runs as the current scene under a live diagnosis of the project's rule packs, which must raise its one fault
## (CPU-NODES-001) and no other rule; then the finding's evidence is gathered from the running game and its prompt
## built with the game's own redactor. The prompt must name the rule, the scene's `res://` path, the measured count
## of nodes processing and how to verify the fix, and hold nothing the redactor would still take out. The regressions
## it catches: a broken scene that no longer shows its fault, or shows a second one; evidence that loses the scene or
## the figure; and a prompt that leaks a path, a user's or a machine's name.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const Proofs := preload("res://diagnose/proofs.gd")
const SCENE := "res://broken/coin_field.tscn"
const RULE := "CPU-NODES-001"
## The coins the scene lays out (its rows by its columns): each a node with a process step of its own.
const COINS := 30 * 40
## The frame rate the scene runs at, so the check spares the machine.
const FRAME_RATE := 60


func run(checks: Checks, tree: SceneTree) -> void:
	var args := OS.get_cmdline_user_args()
	if args.has("--guide-off") or args.has("--diagnose-off"):
		return
	var host_before := GubbinsHost.get_installed()
	GubbinsHost.install(GubbinsHost.new())
	var max_fps_before := Engine.max_fps
	Engine.max_fps = FRAME_RATE
	var scene: Node = load(SCENE).instantiate()
	tree.root.add_child(scene)
	tree.current_scene = scene

	# The game's diagnosis, as the findings view makes it: the project's packs, the live figures.
	var diagnosis := GubbinsDiagnosis.new()
	diagnosis.probes = GubbinsProbes.new()
	var fired := PackedStringArray()
	var raised: Array[GubbinsFinding] = []
	diagnosis.finding_raised.connect(func(finding: GubbinsFinding) -> void:
		fired.append(finding.get_rule_id())
		if finding.get_rule_id() == RULE:
			raised.append(finding))
	diagnosis.acquire()
	# For the proof horizon, past the last window at which any core rule can first be raised, so "nothing else" covers
	# every rule: a span to watch, not a timing.
	var started := Time.get_ticks_usec()
	while Time.get_ticks_usec() - started < Proofs.HORIZON_SECONDS * 1_000_000.0:
		await tree.process_frame
	checks.expect_eq(fired, PackedStringArray([RULE]), "the broken scene raises its one fault and nothing else")

	if not raised.is_empty():
		var finding := raised[0]
		var evidence := GubbinsEvidence.gather(finding)
		var prompt := GubbinsPromptBuilder.new().build(evidence)
		checks.expect(prompt != null, "its prompt is built")
		if prompt != null:
			_check_prompt(checks, finding, prompt.get_text())
	diagnosis.release()
	tree.current_scene = null
	scene.free()
	await Checks.frames(tree, 2)
	Engine.max_fps = max_fps_before
	GubbinsHost.install(host_before)


func _check_prompt(checks: Checks, finding: GubbinsFinding, text: String) -> void:
	checks.expect(text.contains("**%s**" % RULE), "the prompt names the rule")
	checks.expect(text.contains("`%s`" % SCENE), "the prompt names the scene by its res:// path")
	var nodes: float = finding.get_evidence().get("nodes_processing", 0.0)
	checks.expect(nodes >= COINS, "the finding measured every coin processing (%d)" % nodes)
	checks.expect(text.contains("| `nodes_processing` | %s |" % Checks.count_text(int(nodes))),
			"the prompt gives the measured count of nodes processing")
	checks.expect(text.contains("## Verify the fix") and
			text.contains("nodes_processing <= budget.nodes_processing * 0.9 for 5s"),
			"the prompt says how the fix is verified")
	# Nothing personal: the game's own redactor (told this machine's folders and user and host names) finds nothing left
	# to take, and the project's folder, which it would have turned into res://, is not there.
	var redactor := GubbinsRedactor.for_this_game()
	checks.expect_eq(redactor.redact(text), text, "the redactor finds nothing personal left in the prompt")
	var left := []
	for kind: String in redactor.get_counts():
		if redactor.get_counts()[kind] != 0:
			left.append(kind)
	checks.expect(left.is_empty(), "no kind of personal data is left (%s)" % [left])
	var project := ProjectSettings.globalize_path("res://").trim_suffix("/")
	checks.expect(not text.contains(project) and not text.contains(project.replace("/", "\\")),
			"the project's folder is not in the prompt")
