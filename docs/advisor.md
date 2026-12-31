# Advisor: which rewrite a hot path needs

The advisor looks at the hot path behind a finding and says what to change: do less work, fix the
script, or move the work to C++, to worker threads or to a shader. It says why, how
sure it is, what to do first, and why it did not choose the others. It can also say that no change is
worth it. With each change that it advises, it gives **a rewrite prompt** for a coding agent.
Stability: **experimental** (its API may change before 1.0).

The advisor needs Diagnose and Guide. With the Project Setting `gubbins/modules/advisor/enabled` off
(or `GUBBINS_MODULE_ADVISOR=OFF` at build time, or Diagnose or Guide off), it does nothing at all.
On, it does nothing until something watches a diagnosis (a findings view that is shown, or an agent that asks for the
findings) and a finding stands that it can advise on.

It also needs numbers from [Capture](capture.md). Without Capture it cannot measure a hot path, and
it says so. [How the advisor decides](advisor_rules.md) has its evidence and its rules.

| Question | Section |
|---|---|
| How do I get an advice? | [Use it](#use-it) |
| Which rewrites does it know? | [The targets](#the-targets) |
| How large is the gain? | [The gain](#the-gain) |
| How do I give the work to an agent? | [The rewrite prompt](#the-rewrite-prompt) |
| What does it cost the game? | [Its cost](#its-cost) |

## Use it

1. Put a cost scope around each system that can be slow, and note what each call works on:

   ```gdscript
   func _turn(prop: Node3D) -> void:
   	GubbinsScope.begin_for(&"props.turn", prop)
   	prop.rotate_y(_speed * _delta)
   	GubbinsScope.end_with(prop.rotation.y)
   ```

   A scope with only `begin` and `end` also works. The notes tell the advisor more: whether the work
   is for objects out of view, whether its result changes, and how its time grows (see
   [Cost scopes](scopes.md#time-a-block)). Note the elements of a scope that loops over them: some
   rules need their number.
2. Run the game with a [findings view](guide.md#the-findings-view) shown.
3. When a processor or physics finding stands, the view says that its hot paths are being measured.
   The advice follows.
4. Select the finding to read the advice. Press **Copy rewrite prompt** to preview the prompt and
   copy it.

## The targets

The advisor weighs the first two targets before the others, because they cost the least:

| Target | It fits | It does not fit |
|---|---|---|
| Do less work | Work for objects that are out of view, results that do not change, variables that are a function of the time, work that could run less often. | Work that is all needed, each frame. |
| Script fix | Variables with no type in a loop, node lookups on the hot path, many engine calls in a loop, a loop over a list inside a loop over the same list. | A script that is already lean. |
| C++ | Logic with many branches or much state, many small objects, arithmetic loops whose result the script needs at once. | A loop that mostly calls the engine: those calls cost the same from C++. |
| Worker threads | A loop over 1,000 or more elements of packed arrays, where no turn needs another one. | A loop that calls a node, or whose turns read what other turns write. |
| Compute shader | Such a loop over 4,096 or more elements that fills the buffer of a `MultiMesh`, and nothing else gets the result. | A result that the game's logic reads, or that a variable of the script keeps. |
| Vertex shader | Such a loop over 256 or more instances, where each value comes only from the instance's number and from values that all share, such as the time. | A value that is stepped on each frame, or that the script keeps for each instance. |
| Fragment shader | Loops that fill a whole image of 4,096 or more pixels, each from its place and from values that all share, and the image is only drawn. | A pixel that reads its neighbour, or an image that other code reads. |

The last four need [a proof](advisor_rules.md#the-proof). Their time must also grow in line with their elements, so their scope must
note its elements, and the number must vary.

A hot path can need more than one change. The advice then gives **steps**: first the ways to do less
work, then the script fixes. After the steps it recommends one rewrite, if one fits. A rewrite that rests on a proof
goes before C++. If none fits, it recommends the step it is most sure of. It gives no advice whose
confidence is below `gubbins/advisor/maybe_confidence`.

**From a script**, `GubbinsAdvisor.get_shared().advise(finding)` gives the advice of a finding that a view
shows (a `GubbinsAdvice`), `GubbinsPrompt.of_rewrite(finding)` gives its rewrite prompt, and `advise_figures(hot_path, figures, script)` judges figures of your own.
The advisor works only while something watches a diagnosis: a findings view that is shown, Pitwall's tool
`performance`, or a script that calls `watch(diagnosis)` and later `unwatch(diagnosis)`.

**How strong the advice is:**

| Strength | What it means |
|---|---|
| strong | The confidence is at least `gubbins/advisor/strong_confidence` (0.7). |
| maybe | The confidence is at least `gubbins/advisor/maybe_confidence` (0.4). |
| not worth it | No port and no step fits. The reason is often that the hot path spends its time in the engine's own calls. The advice then has no rewrite prompt. |
| not known | No port and no step fits, but nothing shows that no change is worth it. The advice says why: the source was not read, the hot path calls code that the advisor did not read, or figures are not measured. It names these calls and figures, and says what to note. Put a cost scope in that code, or add the note, then measure again. |

For each rewrite that is not chosen, the advice gives the reason: what blocks it (calls for objects out of view or
with unchanged results, a script to fix first, a measured ratio below 1.5, a hot path that takes less than a tenth
of the process step's budget), that nothing in the evidence calls for it, that nothing proves it, or that it ranks
after the one chosen.

If the script already gives a note and the figure still cannot be measured, the advice does not ask for
that note again. It says what stays unknown. For example, with a number of elements that never changes, no
measurement can show how the time grows. The path can then be not worth a rewrite at that number.

**Who else reads the result.** The advisor reads one script, so it cannot see whether another script
reads what the hot path works out. It also does not follow a second name of the same list or object. When
it finds no reader, that means "nothing found in this script", and no more. Check the other scripts before you
follow the advice.

## The gain

**The gain of each rewrite is not yet measured.** The gain depends on the shape of the work, the
target and the platform, so it must come from a measurement. The sample project holds
[calibration pairs](../project/calibration/README.md): typical shapes of work, each written in
GDScript and in C++. They are checked to give equal results. They are
not timed yet on any platform.

`addons/gubbins/advisor/calibration.tres` (`GubbinsCalibration`) holds the measured ratios. Each entry has a
`shape`, a `target`, a `platform`, the `low` and the `high` ratio, and the `engine`, `measured_on` and `method` of
the measurement. An entry that lacks one is reported and left out. The file ships empty. With no ratio for a
platform, the advice says that the gain is not yet measured, and gives no number. With one, the advice gives the
gain as a range. Where the smallest ratio is below 1.5, the port is not advised.

## The rewrite prompt

**Copy rewrite prompt** builds a prompt for the recommended change from the same parts as the
finding's own prompt: the same preview, size cap, redaction and evidence bundle (see
[guide.md](prompts.md#the-prompt)). Each template has a cut order of its own. There is one shipped template a target, in
`addons/gubbins/prompts/rewrite/`: `do_less_work`, `script_fix`,
`native_cpp`, `worker_thread`, `compute_shader`, `vertex_shader` and `fragment_shader`. The Project Setting `gubbins/advisor/templates` is a
dictionary from a target's name to a template file of your own.

Each prompt tells the agent to do this, in order:

1. Record a capture and write the numbers down, before any change.
2. Do the steps, and measure after each one. If the finding is gone, stop.
3. Do the rewrite. The C++ prompt covers godot-cpp for the engine's version, the
   binding, ownership, threads, and the build and export for each platform. The others cover the tasks or the
   shader, and what to compare.
4. Keep the script's public API: its signals, methods and exported properties are listed.
5. Test that the old and new versions agree, and keep the old one until they do.
6. Repeat the capture, and report the numbers before and after.

## Its cost

What the advisor costs a game is **not yet measured** for this version. Off, or on with no findings
view shown, it does nothing. With one shown and no finding it advises on, it holds nothing. For such
a finding it holds scope figures for one window, so the game's scopes record in that time; then
it lets go. It reads the project's scripts on the engine's worker threads, once at the first ask, and
again only the files that changed.
