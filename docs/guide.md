# Guide: guidance, verified fixes and prompts for an agent

Guide explains each finding Diagnose raises and helps you act on it. For each rule it gives
**guidance**: what the finding means, its likely causes, what to check first, the fixes with their
trade-offs, and Godot's own documentation. It **verifies** a fix: once a finding resolves, the
guidance's verify clause must hold for its sustain window before the finding is marked verified. And
it builds **a prompt for a coding agent**, a self-contained Markdown brief of the finding and its
evidence, with paths and names redacted, and can export the **evidence bundle** beside it.
It shows all of this in **the findings view** (`GubbinsFindingsView`), a control a game places where
it likes, and previews every prompt before it is copied (`GubbinsPromptPreview`).
Stability: **experimental** (its API may change before 1.0).

Guide needs Diagnose. With the Project Setting `gubbins/modules/guide/enabled` off (or Diagnose
off, or `GUBBINS_MODULE_GUIDE=OFF` at build time) it does nothing at all: no guidance is read, no
diagnosis verifies anything, and the prompt builder and the evidence writer build and write nothing.
On, it still does nothing until asked: the guidance packs are read at the first ask.

## Guidance

A guidance is a `GubbinsGuidance`, a text `.tres` that a rule names by its id
(`GubbinsRule.guidance_id`):

| Field | What it is |
|---|---|
| `id` | A stable id, such as `guide.cpu.script`. A later guidance of the same id replaces an earlier one. |
| `title` | Its title. |
| `meaning` | What the finding means. |
| `causes` | Its likely causes, one a line. |
| `first_checks` | What to check first, in order. |
| `fixes` | The fixes, each a `GubbinsGuidanceFix`: what to do (`action`) and what it costs to do it (`trade_off`). |
| `links` | Documentation, each a `GubbinsGuidanceLink` (`title`, `url`), Godot's own documentation first. |
| `verify` | What holds once the cause is fixed: an expression of the trigger language, with an optional `for`. |

Every text is an English source string, passed through the host's `translate` when it is shown, so a
game's translation catalogue can carry it. A sentence that carries a value is one string with a named
placeholder (`{count} logical cores`), filled after translation, so a translation may move the value.

```
[gd_resource type="GubbinsGuidance" format=3]

[sub_resource type="GubbinsGuidanceFix" id="fix_1"]
action = "Bake the static lights."
trade_off = "Baking time, and baked light does not change at run time."

[sub_resource type="GubbinsGuidanceLink" id="link_1"]
title = "3D lights and shadows"
url = "https://docs.godotengine.org/en/stable/tutorials/3d/lights_and_shadows.html"

[resource]
id = &"gpu-over-budget"
title = "The GPU takes longer than its budget"
meaning = "..."
causes = PackedStringArray("...", "...")
first_checks = PackedStringArray("...", "...")
fixes = Array[GubbinsGuidanceFix]([SubResource("fix_1")])
links = Array[GubbinsGuidanceLink]([SubResource("link_1")])
verify = "gpu <= budget.gpu_ms * 0.9 for 5s"
```

### Packs

A guidance pack is a folder of guidance resources, read exactly as rule packs are: the shipped core
pack, `addons/gubbins/guidance/core/`, first, then the folders of the Project Setting
`gubbins/guidance/packs` in order; each folder's files in the order of their names (the loader's own
listing, so it works in an exported game); a later guidance of an id replaces the earlier in its
place. A pack folder that does not exist, a file in one that is not a `GubbinsGuidance`, and a
guidance with no id are reported (`GubbinsGuidebook.get_problems()`, and printed as errors).

`GubbinsGuidebook` holds them: `GubbinsGuidebook.get_shared()` is the game's (null while Guide is
off), `get_guidance(id)` finds one, `get_ids()` lists them and `reload()` reads the packs again. A test
or a tool makes its own and gives it `guidance` of its own in place of the packs.

### The core guidance

The core pack holds one guidance for each rule of Diagnose's core pack, with Godot 4.8's own advice:

| Rule | Guidance | Verify clause |
|---|---|---|
| `CPU-SCRIPT-001` | `guide.cpu.script` | `process.mean <= budget.process_ms * 0.9 for 5s` |
| `CPU-NODES-001` | `guide.cpu.nodes_processing` | `nodes_processing <= budget.nodes_processing * 0.9 for 5s` |
| `GPU-COMPILE-001` | `guide.gpu.pipeline_compiles` | `slope(compiles_draw, 1s) == 0 for 10s` |
| `CPU-DRAWCALLS-001` | `guide.cpu.draw_calls` | `draw.mean <= budget.draw_ms * 0.9 for 5s` |
| `GPU-SHADOW-001` | `guide.gpu.shadows` | `gpu <= budget.gpu_ms * 0.9 for 5s` |
| `GPU-FILL-001` | `guide.gpu.overdraw` | `gpu <= budget.gpu_ms * 0.9 for 5s` |
| `GPU-GI-001` | `guide.gpu.global_illumination` | `gpu <= budget.gpu_ms * 0.9 for 5s` |
| `PHYS-JITTER-001` | `guide.physics.jitter` | `physics_interpolation == 1 or max(frame_cap - 1000 / physics_ticks, 1000 / physics_ticks - frame_cap) <= 0.5 for 3s` |
| `PHYS-COST-001` | `guide.physics.cost` | `physics.mean <= budget.physics_ms * 0.9 for 5s` |
| `MEM-LEAK-001` | `guide.memory.leaks` | `slope(orphan_nodes, 5s) <= 0 and slope(resources, 5s) <= 0.1 and slope(objects, 5s) <= 2 for 30s` |
| `CPU-LOG-001` | `guide.cpu.log` | `log.per_second <= 2 for 5s` |
| `CPU-LOG-002` | `guide.cpu.idle_log` | `log.idle_hooks == 0 for 6s` |

The core pack also holds a guidance for each of the seven rewrites that the
[advisor](advisor.md) can recommend, `guide.advisor.<rewrite>`.

A time is verified at 90 % of its budget, not at the budget itself, so a fix that only just scrapes
under the line is not called verified; a leak's counts must have stopped rising for 30 seconds.

## Verified fixes

A finding is resolved when its rule's trigger has lapsed for the rule's sustain window. A fix is
verified when, after that, the guidance's verify clause has held for its own sustain window (its
`for`; without one, the rule's trigger's). The watch starts with the window after the one that
resolved the finding. Then the diagnosis marks the finding verified (`GubbinsFinding.is_verified()`,
`get_verified_usec()`) and emits `finding_verified`. If the rule is raised again first, the watch
ends and the old finding is never verified; the new finding is watched once it resolves.
`GubbinsDiagnosis.get_verifying()` lists the resolved findings still watched.

The verify clause is compiled once, with the rules, by the same compiler and over the same metrics,
and evaluated in the same pass, once a diagnose window, allocating nothing; it is evaluated at every
window, so a `slope` in it has its window full when the watch starts. A fault in a verify clause
fails at load, as a rule's does, and is reported under the guidance's id
(`gpu-over-budget: verify, column 1: unknown metric 'gpus'`), once however many rules share it; the
rule loads without a verify clause. A rule whose `guidance_id` names no guidance is reported too
(`GPU-EXAMPLE-001: guidance_id: names no guidance 'gpu-over-budget'`). A diagnosis reads the verify
clauses from the shared guidebook while Guide runs, or from its own `verify_source` (a
`GubbinsGuidebook`), and compiles them again when that guidebook reloads.

A finding also keeps the "Bound by" verdict as it was raised (`get_verdict()`), where the diagnosis
read one (its rules read a `bound_by.<cause>` figure; a test's `GubbinsScriptedMetrics.verdict`).

## The prompt

`GubbinsPromptBuilder.build(evidence)` builds the prompt for an agent of one finding: plain
Markdown, with no syntax of any one agent, that states the task, the evidence, the rule and its
guidance, how to verify the fix and re-measure with the suite, the constraints (keep the public API,
measure before and after) and the definition of done.

```gdscript
var evidence: GubbinsEvidence = GubbinsEvidence.gather(finding) # the environment and the scene, now
var prompt: GubbinsPrompt = GubbinsPromptBuilder.new().build(evidence)
print(prompt.get_character_count(), " characters, about ", prompt.get_token_estimate(), " tokens")
print(prompt.get_redactions()) # each kind's count

# Copy it through the preview: nothing reaches the clipboard without it, unless the developer has
# turned it off (the Project Setting gubbins/prompt/preview).
if ProjectSettings.get_setting("gubbins/prompt/preview"):
	var preview := GubbinsPromptPreview.new()
	add_child(preview)
	preview.open(evidence, prompt) # its Copy button copies exactly the text it shows
else:
	DisplayServer.clipboard_set(prompt.get_text())
```

The findings view's own action does all of this for a finding: `copy_prompt(finding)` gathers the
evidence, builds the prompt and previews it, or copies it at once with the preview off (see
[The preview](#the-preview)).

**The evidence** (`GubbinsEvidence`) is the finding (its rule, severity, cost, its measured values,
the places that it names and the verdict), where the game ran (the engine's version, the renderer,
the platform, and the hardware as classes: the processor's vendor and logical cores, the graphics adapter's vendor and
whether it is integrated, the physical memory's tier, such as "32 GiB class", and the name, runtime and
refresh rate of a headset that the XR module measures; never a processor's or a graphics adapter's model, a serial, a machine's name or
a user's), the scene and node paths, and the file name of an exported
bundle. `gather` reads it from the running game; a tool sets each field itself.

**Each measurement** is written as the panel writes it (its unit and precision) with how it was read:
"mean of every frame in the 1 s window", "sampled 4 times a second, meaned over the window", "over the
last 1,200 frames, at the window's end", "the game's budget" or "at the window's end".

### The template

The prompt is a `GubbinsPromptTemplate` filled in: a text `.tres` with Markdown `text` holding named
placeholders, `{{name}}`, and a `cut_order`. The shipped template is
`addons/gubbins/prompts/default.tres`; a project names its own in the Project Setting
`gubbins/prompt/template` (empty: the shipped one). The placeholders:

| Placeholder | What it holds |
|---|---|
| `rule_id`, `rule_title`, `rule_version`, `severity`, `area`, `guidance_id` | The rule's. |
| `cost` | What the finding costs ("2.00 ms a frame over its budget", "none in frame time", "not measured"). |
| `verdict` | The "Bound by" verdict as the finding was raised. |
| `trigger` | The rule's trigger. |
| `measurements` | A table of the evidence's metrics, values and how each was read, then the places that the finding names. |
| `environment` | A list of the engine, renderer, platform and hardware classes. |
| `scene` | The scene and the node paths. |
| `evidence_file` | A sentence naming the exported bundle by its file name, or nothing. |
| `meaning`, `causes`, `first_checks`, `fixes`, `links`, `verify` | The guidance's, as Markdown. |
| `baseline` | The baselines taken in the finding's scene, or how to save one (see [benchmark.md](benchmark.md)). |
| `cut_notice` | What was cut to fit the cap, or nothing. |

**The kind.** A template's `kind` says what its prompt asks for. `KIND_FINDING` (the default) is the
prompt to fix a finding. `KIND_REWRITE` is a prompt to rewrite the finding's hot path. A template of
that kind may also name these placeholders:

| Placeholder | What it holds |
|---|---|
| `hot_path`, `source_lines` | The hot path, and its lines of source. |
| `recommended`, `strength`, `confidence` | The rewrite advised, how strongly, and how sure the advice is. |
| `steps` | What to do before the rewrite, in order. |
| `why_not` | Why each other rewrite was not chosen. |
| `gain`, `target_costs` | What the rewrite gains, and what it costs. |
| `signals`, `static_read`, `sources` | The measured numbers, the reading of the source, and where each came from. |
| `public_api` | The script's public API, which the rewrite keeps. |

A template of the kind `KIND_FINDING` that names one of them has a fault. `GubbinsPromptBuilder`
builds the prompt of a finding: with a template of the kind `KIND_REWRITE` it reports an error and
builds nothing. The advisor has a builder of its own, which fills a rewrite's template from its advice
(see [advisor.md](advisor.md#the-rewrite-prompt)).

A placeholder the template's kind does not have, or a `{{` with no `}}` on its line, is a fault,
listed by `get_problems()` with its line and column (and printed once by a builder); it stays as
literal text. A name in `cut_order` that is no placeholder of the kind is a fault too. A placeholder
left empty leaves no gap: a run of blank lines becomes one.

### The size cap and the cut

A prompt is at most `gubbins/prompt/max_characters` characters (12,000 by default; a builder's own
`max_characters` overrides it). Characters are Unicode code points, as Godot's `String.length()`
counts them. While the prompt is over its cap the builder cuts the next placeholder of the
template's `cut_order` that has content (the shipped order: links, likely causes, fixes, environment,
first checks, scene and node paths, measurements), whole, so a table or a list is never cut
part-way: its place says "_Cut to fit the prompt's size cap._", and `cut_notice` lists every block
cut. A prompt still over its cap once every listed block is cut (a template of its own, or a cap far
below the default) is cut short where its last Markdown block that fits starts (a line after a blank
line, never inside a table, a list or a fenced code block, so each is kept whole or left out) and
ends with a line of its own that says so (`GubbinsPrompt.is_truncated()`); a placeholder not in
`cut_order` is never cut. The core rules' prompts fit the default cap whole.

**The token estimate** is the characters divided by four, rounded up: English prose and Markdown
come to about four characters a token in the common tokenisers. It is an estimate for the preview,
not a count any one model gives.

**Preview.** The Project Setting `gubbins/prompt/preview` (on by default) says whether a prompt is
shown before it is copied; the findings view reads it (see [The preview](#the-preview)).

## The findings view

`GubbinsFindingsView` is a native `Control`: put it in a window, a scene or a theme of your own, as
you do Redline's `GubbinsPanelView` (the sample project's main scene, `project/demo/demo.tscn`,
shows the two side by side over the broken sample scene).

```gdscript
var view := GubbinsFindingsView.new()
view.diagnosis = my_diagnosis # optional: without one, the view makes its own
add_child(view)
view.prompt_copied.connect(func(finding, text, to_clipboard, previewed): print(finding.get_rule_id()))
```

Each finding is a row: its severity, its rule's title, what it costs a frame (in milliseconds, as
the panel writes them; `---` for a rule with no cost), the "Bound by" verdict as it was raised, its
state (standing, resolved or verified), and **Copy prompt for an agent**. The line of the state also
gives the rule's id and area, when the finding was raised, resolved and verified, and how many values
of evidence it has. Standing findings come
first, then resolved ones, then verified ones; within each, the costliest first and a finding with
no cost last. A rule has one row: raised again, its new finding takes the row. Select a row (click
it, or reach it with the keyboard and press it) to see its guidance below the list: what it means,
the likely causes, what to check first, the fixes with their trade-offs, the evidence captured when it
was raised, the documentation (each link opens in the system's browser) and how the fix is verified. A
rule whose guidance is not installed says so. Drag the split between the list and the guidance to give
either one more room.

**Rewrite advice.** While the [advisor](advisor.md) runs, a finding for which it recommends a rewrite has
a second action, **Copy rewrite prompt** (`copy_rewrite_prompt(finding)`). It takes the same way
through the preview. The selected finding shows the advice above its guidance: what is recommended
first, with its strength, hot path and expected gain; then what to do before it; then why the other
rewrites were not chosen; then what the advice rests on. While the hot paths are being measured, or
where there can be no advice, the view says so. With no advisor it shows none of this.

**The diagnosis.** A game that runs a `GubbinsDiagnosis` of its own gives it to the view
(`diagnosis`); a view given none makes its own (the project's rule packs over the live figures) the
first time it is shown, and keeps it. Either way the view holds it (`acquire`) only while it is
shown, as a board holds what it shows, so a hidden view keeps no diagnosis working.

**Built from standard controls.** The view is buttons, labels and scroll containers, so it is
clickable, scrollable, reachable by keyboard and themed ([theme](theme.md)). The colours it sets
itself are the host's palette roles (`text`, `text_muted`, `accent`, `background`, and `good`,
`warning` and `bad` for states and severities; `show_background` off leaves the background to the
window); its tooltips go through the host's `show_tooltip` (Godot's own where the host shows none);
every text passes the host's `translate`.

**What it costs.** It updates only on the diagnosis's signals: `finding_raised`, `finding_resolved`,
`finding_verified`, and `costs_changed`, which a diagnosis emits after an evaluation that changed a
standing finding's cost, so the order and the costs shown stay current; and on `advice_changed`,
which the rewrite source emits, for that finding's advice alone. It never processes a frame.
Its rows are a pool, made as the list first grows and reused, never freed; a row whose finding,
state, cost and wording are as shown is not written again. Hidden, out of the tree, or with Guide
off, it does nothing: it holds no diagnosis, has nothing watched for advice and listens to no signal,
and with Guide off it makes
no control at all. Shown again, it reads the diagnosis's findings once (`get_findings`,
`get_verifying`) and goes on.

## The preview

**Copy prompt for an agent** gathers the finding's evidence from the running game
(`GubbinsEvidence.gather`), builds the prompt (`GubbinsPromptBuilder`) and shows it in a dialog,
`GubbinsPromptPreview`, before anything is copied. The dialog shows:

- the exact text that will be copied, read-only and scrollable, in a monospace font (a theme that
  gives the type variation `GubbinsPromptText` a font of its own keeps it);
- its size in characters against the cap, and the approximate token count;
- what was redacted, each kind with its count ("Redacted: user names 1."), or that nothing was;
- what was cut to fit the cap, by the names the prompt's cut notice uses, and whether it was still
  cut short between blocks;
- **Export the evidence bundle**: it writes the bundle on the engine's worker threads (never
  blocking a frame) and, once it is written, builds the prompt again, which then names the bundle's
  file; if the writing fails, the dialog says why and the prompt stays as it was.

**Copy to clipboard** hands that text, exactly as shown, to `DisplayServer.clipboard_set`. Nothing
reaches the clipboard from the view without the preview, unless the Project Setting
`gubbins/prompt/preview` is off: then the action copies at once and the view's status line says it
copied without a preview. On a display with no clipboard (a headless run) nothing is copied, and the
status line says so. Either way the view emits `prompt_copied(finding, text, to_clipboard,
previewed)` with the text; for a rewrite prompt it emits `rewrite_prompt_copied` in its place, with
the same values.

## The broken sample scene

The sample project's `project/broken/coin_field.tscn` is a small level with one clear, fixable
performance fault, for trying the guidance and the prompt on a real scene: a field of coins to
collect, each spinning and bobbing where it was placed. Run it (or the demo scene, which shows it
with the panel and the findings view) and Diagnose raises the fault within a few seconds.

What the fault is **not**, so the hunt starts in the right place: it is not the coins' meshes or
materials, not draw calls or the GPU (each coin is a small mesh that casts no shadow), not physics
(there is none), not a leak (nothing is made after the level loads), and not the size of the level.
The scene itself carries no hint of the fix; the finding's guidance and its prompt are the way in.

## The redactor

The redactor (`GubbinsRedactor`, in the core) runs on the whole prompt after the template is filled,
and on each evidence bundle, so a path inside an error message is caught as well as one in a field.
`GubbinsRedactor.for_this_game()` is told the project's folder (`ProjectSettings.globalize_path("res://")`),
the user data folder, the user names (the `USERNAME`, `USER` and `LOGNAME` environment variables and
the home folder's own name) and the host names (the machine's own, from the operating system:
`GetComputerNameExW` on Windows, its NetBIOS, DNS host and full names, and `gethostname` on Linux,
since a desktop launch's environment often lacks them; then `COMPUTERNAME`, `HOSTNAME` and `HOST`); a
tool sets them itself. It makes one pass over the text, and each place is matched by the first rule that matches
there:

- **Paths.** An absolute path starts with a drive letter, a colon and a slash of either kind; two
  backslashes or two slashes (a network path); a slash after a space, an opening bracket or quote,
  one of `= , ; |`, or the start (never after a colon, so `res://` and web links pass); or a tilde and a slash. It runs to
  a space, a quote, a backtick or one of `< > | * ?`, and on past a single space into a word that
  holds a slash and starts no path of its own (a folder with a space in its name), less closing
  punctuation. One inside the project's folder becomes `res://` and the rest with forward slashes;
  one inside the user data folder `user://` and the rest (each folder matched as it is, spaces and
  all; drive-letter and network paths without regard to case or slash kind); any other is
  `<outside project>`. A single-slash path needs two parts. A path under `/root` counts as the root
  user's home only when it holds a dot before any colon: Godot's node paths start with `/root`, and a
  node's name never holds a dot, so `/root/Main/Player` is kept.
- **Email addresses** become `<email>`.
- **Secrets by name**: after a name such as `password`, `token`, `secret`, `credentials` or `api_key` and a `:` or `=`,
  all the rest of that block of the prompt goes, and a mark says so: `[hidden: the rest of this entry after
  the word password]`. The redactor does not look for the end of the value, because a wrong guess would show a
  part of it. The words of a name are compared, so `DBPassword` and `db_password` are both known, and
  `tokenizer` is kept. In the JSON of a bundle, each text is a block of its own, and only the value of a
  secret key goes.
- **Keys**: a private key block, the user and password in a web address, and the key after `Bearer` or
  `Basic` become `<token>`.
- **IP addresses**, IPv4 (four numbers of 0 to 255) and IPv6 (hexadecimal groups joined by colons,
  with a `::`, six groups or more, or three or more with a letter, so a time such as `12:30:45` is
  kept), become `<ip address>`.
- **Tokens**: a run of letters, digits and `+ = _ -` that is 32 hexadecimal digits or more, a UUID,
  16 characters or more after a well-known key prefix (such as GitHub's, GitLab's, Slack's, Stripe's,
  AWS's and Google's), or 24 characters or more with at least two digits, two capitals and two small
  letters that changes between them at least once every two characters (random text does; a long
  CamelCase name with a number does not), becomes `<token>`.
- **Names**: each user and host name (and a host name's first label), without regard to case, where
  no letter or digit touches it on either side, becomes `<user>` or `<host>`. A name of fewer than
  three characters and the generic account names (`root`, `admin`, `administrator`, `user`, `users`,
  `guest`, `runner`, `default`, `public`, `home`, `localhost`) are left: they identify no one and are
  everyday words.

In doubt, it takes out too much rather than too little. Still, no list of names is complete, so it cannot
prove that a text holds nothing private. Read a prompt or a bundle before you share it.

It counts what it did by kind: `project_path`, `user_path`, `outside_path`, `user_name`, `host_name`,
`email`, `ip_address` and `token` (`get_counts()`, `GubbinsPrompt.get_redactions()`). Its rules are
prepared once, when an input changes; a redaction allocates (it runs on a copy, never in a frame).

## The evidence bundle

`GubbinsEvidenceWriter.write(evidence)` exports the bundle: the evidence as JSON
(`GubbinsEvidence.to_dictionary()`, an unmeasured value as null) and the frame history (each part of
the last 600 frames, oldest first, where the sampler is already on) as CSV beside it, to
`user://gubbins/evidence/<rule>-<yyyymmdd>-<hhmmss>.json` and `.csv` (UTC; `-2`, `-3` and so on where
a bundle of that name exists). It sets the evidence's `evidence_file` to the JSON file's name, so the
prompt names the file by its name alone and says that the developer will attach it.

The snapshot is taken on the calling thread (a copy of the evidence and of the frame history; the
sampler is never turned on for it), and the writing, the redaction and the JSON run on the engine's
`WorkerThreadPool`, so no frame waits on the disk. `written(file_name, error)` is emitted on the main
thread once both files are written. Both are redacted as a prompt is. Screenshots and save data are
never part of a bundle.

## The proofs

- The redactor's corpus (`tests/native/test_redactor.cpp`): paths of Windows, Linux, macOS and
  Android, names in node paths and in error messages, emails, addresses and tokens, assembled at run
  time from synthetic parts (so no file of the repository holds text the personal-data scan refuses):
  nothing personal survives, and every project path comes back as `res://`.
- The template, the fill, the cut and the token estimate (`tests/native/test_prompt.cpp`), and the
  verify clause in the rules engine (`tests/native/test_rule_engine.cpp`).
- The checks (`project/tests/check_guide.gd`): the bindings and settings, every core rule's guidance
  resolving whole and its verify clause compiling, verified findings end to end on scripted figures
  (every core rule's fix verified once its cause goes), the packs, the faults, the prompt's cap and
  cut, the template's faults and the evidence bundle; and, run with Guide switched off, that nothing
  of it does any work.
- The findings view and the preview (`project/tests/check_findings_view.gd`), driven through their
  own controls' signals on a scripted diagnosis: the rows follow each raise, resolve, verify and
  change of cost in their order, the pool's rows are reused, a hidden view (and, run with Guide
  off, any view) does no work and holds nothing, the guidance shown is the selected finding's, the
  text copied is the text shown, the counts shown are the builder's, rewrite advice from a scripted
  source is shown in its order and its prompt built by its own builder, the preview switched off
  copies at once and says so, and an exported bundle is then named by the prompt.
- The broken sample scene (`project/tests/check_broken.gd`): run headless as the current scene under
  the project's own diagnosis for the proof horizon, it raises `CPU-NODES-001` and no other rule;
  the prompt built from its gathered evidence names the rule, the scene's `res://` path, the
  measured count of nodes processing and the verify clause. The scene's root is named after a
  synthetic user (assembled at run time and told to the game's own redactor as a user name), so the
  gathered node path carries a personal value into the builder: the prompt keeps the node path with
  the name taken out and counted, so a builder that stops redacting fails it.
- **Deferred: a prompt pasted into an agent leads to the fix** (a recorded manual check, not yet
  run). Its steps: (1) build the library and stage the sample project (see
  [building.md](building.md)); (2) open `project/` in Godot 4.8 and run the main scene; (3) wait
  until `CPU-NODES-001` is listed in the findings view, select it and check its guidance; (4) press
  **Copy prompt for an agent**, export the evidence bundle in the preview, check the text and the
  redaction counts, and copy it; (5) in a fresh copy of the sample project, give the prompt and the
  bundle to a coding agent with nothing else, and let it change the project; (6) run the main scene
  again: the fix passes when `CPU-NODES-001` is not raised for the proof horizon (28 diagnose
  windows, 28 seconds at a steady frame rate) or, raised, resolves and is marked verified, and the
  coins still spin and bob; (7) record the agent, its model, the change it made, and the figures
  before and after.
- A golden prompt for each core rule (`project/tests/check_prompts.gd`, `project/tests/prompts/`): fed
  fixed evidence, the built prompt equals its committed file. Run the checks with
  `-- --update-golden` to write them afresh after a deliberate change, and review the diff.

## Its cost

What Guide costs a game is **not yet measured** for this version. Off, or on and not asked, it does
nothing; a hidden findings view does nothing either. A diagnosis with verify clauses evaluates one more compiled program a rule once a diagnose
window, in the pass it already makes, and allocates nothing for it. Building a prompt and redacting
it allocate and run on the calling thread, once a build; an evidence bundle's writing runs on a
worker thread.
