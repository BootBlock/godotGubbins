## The broken sample scene (res://broken/coin_field.tscn), headless, through the real path a developer takes: the scene
## runs as the current scene under a live diagnosis of the project's rule packs, which must raise its one fault
## (CPU-NODES-001) and no other rule; then the finding's evidence is gathered from the running game and its prompt
## built with the game's own redactor. The scene's root is named after a user, a synthetic name assembled at run time
## and told to that redactor as one of the machine's user names, so the gathered evidence carries a personal value
## (the scene's node path) into the builder. The prompt must name the rule, the scene's `res://` path, the measured
## count of nodes processing and how to verify the fix, and hold the node path with the name taken out and counted.
## The regressions it catches: a broken scene that no longer shows its fault, or shows a second one; evidence that
## loses the scene or the figure; and a builder that stops redacting the whole prompt, so the user's name reaches it.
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
	scene.name = _planted_user() + "_field"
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
		var builder := GubbinsPromptBuilder.new()
		builder.redactor = _game_redactor()
		var prompt := builder.build(evidence)
		checks.expect(prompt != null, "its prompt is built")
		if prompt != null:
			_check_prompt(checks, finding, prompt)
	diagnosis.release()
	tree.current_scene = null
	scene.free()
	await Checks.frames(tree, 2)
	Engine.max_fps = max_fps_before
	GubbinsHost.install(host_before)


## The synthetic user the scene's root is named after, assembled at run time so no file holds it.
static func _planted_user() -> String:
	return "quill" + "wort"


## The game's own redactor, told the planted user among this machine's user names.
static func _game_redactor() -> GubbinsRedactor:
	var redactor := GubbinsRedactor.for_this_game()
	var users := redactor.user_names
	users.append(_planted_user())
	redactor.user_names = users
	return redactor


func _check_prompt(checks: Checks, finding: GubbinsFinding, prompt: GubbinsPrompt) -> void:
	var text := prompt.get_text()
	checks.expect(text.contains("**%s**" % RULE), "the prompt names the rule")
	checks.expect(text.contains("`%s`" % SCENE), "the prompt names the scene by its res:// path")
	var nodes: float = finding.get_evidence().get("nodes_processing", 0.0)
	checks.expect(nodes >= COINS, "the finding measured every coin processing (%d)" % nodes)
	checks.expect(text.contains("| `nodes_processing` | %s |" % Checks.count_text(int(nodes))),
			"the prompt gives the measured count of nodes processing")
	checks.expect(text.contains("## Verify the fix") and
			text.contains("nodes_processing <= budget.nodes_processing * 0.9 for 5s"),
			"the prompt says how the fix is verified")
	# The user's name the gathered node path carried is taken out by the builder's redaction, and counted.
	checks.expect(not text.containsn(_planted_user()), "the user's name the evidence carried is not in the prompt")
	checks.expect(text.contains("`/root/<user>_field`"), "the scene's node path is kept, with the name taken out")
	checks.expect(int(prompt.get_redactions().get("user_name", 0)) >= 1, "the prompt counts the user's name redacted")
	# Nothing else personal: the same redactor finds nothing left to take, and the project's folder is not there.
	var redactor := _game_redactor()
	checks.expect_eq(redactor.redact(text), text, "the redactor finds nothing personal left in the prompt")
	var project := ProjectSettings.globalize_path("res://").trim_suffix("/")
	checks.expect(not text.contains(project) and not text.contains(project.replace("/", "\\")),
			"the project's folder is not in the prompt")
