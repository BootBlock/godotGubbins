# Prompts for a coding agent, and the evidence beside them

**Copy prompt for an agent** gives one finding as a task: what was measured, the likely causes, the fixes, and how to verify the
fix. It is a part of [Guide](guide.md). Stability: **experimental** (its API may change before 1.0).

| Question | Section |
|---|---|
| What is in a prompt, and how do I make one from a script? | [The prompt](#the-prompt) |
| How do I change its text? | [The template](#the-template) |
| What is left out of a long one? | [The size cap and the cut](#the-size-cap-and-the-cut) |
| What does the user see before it is copied? | [The preview](#the-preview) |
| Which files can go with it? | [The evidence bundle](#the-evidence-bundle) |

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

## The template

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

## The size cap and the cut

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
