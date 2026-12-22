# Advisor: which rewrite a hot path needs

The advisor looks at the hot path behind a finding and says what to change: do less work, fix the
script, move the work to a compute, vertex or fragment shader, or move it to C++. It says why, how
sure it is, what to do first, and why it did not choose the others. It can also say that no change is
worth it. With each change that it advises, it gives **a rewrite prompt** for a coding agent.
Stability: **experimental** (its API may change before 1.0).

The advisor needs Diagnose and Guide. With the Project Setting `gubbins/modules/advisor/enabled` off
(or `GUBBINS_MODULE_ADVISOR=OFF` at build time, or Diagnose or Guide off), it does nothing at all.
On, it does nothing until a findings view is shown and a finding stands that it can advise on.

It also needs numbers from [Capture](capture.md). Without Capture it cannot measure a hot path, and
it says so.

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
   [Cost scopes](capture.md#cost-scopes)). Note the elements of a scope that loops over them: the
   advisor advises no shader where it does not know how many there are.
2. Run the game with a [findings view](guide.md#the-findings-view) shown.
3. When a processor or physics finding stands, the view says that its hot paths are being measured.
   The advice follows.
4. Select the finding to read the advice. Press **Copy rewrite prompt** to preview the prompt and
   copy it.

## The targets

The advisor weighs the targets in this order, because the first ones cost the least:

| Target | It fits | It does not fit |
|---|---|---|
| Do less work | Work for objects that are out of view, results that do not change, variables that are a function of the time, work that could run less often. | Work that is all needed, each frame. |
| Script fix | Variables with no type in a loop, node lookups on the hot path, many engine calls in a loop, a loop over a list inside a loop over the same list. | A script that is already lean. |
| Compute shader | The same arithmetic for many independent elements, with a result that stays on the GPU. | Few elements, many branches, a result the script needs in the same frame, the Compatibility renderer (it has no compute shaders). |
| Vertex shader | Motion of each element that only the drawing needs, as a function of the time. | Positions that other code reads. |
| Fragment shader | Work for each pixel of a picture. | Pixels that the script reads back. |
| C++ | Logic with many branches or much state, many small objects, arithmetic loops whose result the script needs at once. | A loop that mostly calls the engine: those calls cost the same from C++. |

A hot path can need more than one change. The advice then gives **steps**: first the ways to do less
work, then the script fixes. After the steps it recommends one rewrite: the best shader that fits,
else C++. Where no port fits, it recommends the step it is most sure of. It gives no advice whose
confidence is below `gubbins/advisor/maybe_confidence`.

**How strong the advice is:**

| Strength | What it means |
|---|---|
| strong | The confidence is at least `gubbins/advisor/strong_confidence` (0.7). |
| maybe | The confidence is at least `gubbins/advisor/maybe_confidence` (0.4). |
| not worth it | No port and no step fits. The reason is often that the hot path spends its time in the engine's own calls. The advice then has no rewrite prompt. |
| not known | No port and no step fits, but nothing shows that no change is worth it. The advice says why: the source was not read, the hot path calls code that the advisor did not read, or figures are not measured. It names these calls and figures, and says what to note. Put a cost scope in that code, or add the note, then measure again. |

For each target that was not chosen, the advice gives the reason: what blocks it (a read-back that
would stall the frame, too few elements, a measured ratio below 1.5), that the game's renderer cannot
run it, that nothing in the evidence calls for it, or that it ranks after the one chosen.

If the script already gives a note and the figure still cannot be measured, the advice does not ask for
that note again. It says what stays unknown. For example, with a number of elements that never changes, no
measurement can show how the time grows. The path can then be not worth a rewrite at that number.

**Who else reads the result.** The advisor reads one script, so it cannot see whether another script
reads what the hot path works out. It also does not follow a second name of the same list or object. When
it finds no reader, it says "nothing found in this script", and no more. A shader is advised strongly only where the script gives its result
to a `MultiMesh` or a picture and keeps it in private variables (names that start with `_`). Check the
other scripts before you follow a weaker advice.

## The evidence

Each advice lists what it rests on.

**1. The cost scopes.** The advisor measures for one window of 5 seconds. In the first second it
ranks the game's scopes by their own time alone. A scope's own time is the time on the main thread,
less the time of the scopes inside it. So a scope around your whole update is not taken for the hot
path, and a scope that runs only on worker threads is passed over. Then it measures the costliest few
in full: the own time and calls a frame, the share of calls that were for unseen objects or gave an
unchanged result, the elements, and how the own time grows with them. It advises on the costliest one,
and lets go of the figures. For a processor finding it takes only scopes that the process step can run. For a physics
finding it takes only scopes that the physics step can run.

It can only find a scope whose name is written in a GDScript file, as text or as a constant. It does
not advise on a scope that is named while the game runs, or that is begun in C++.

**2. A reading of the script.** It finds the scope in the project's GDScript files (not in
`addons/`), and reads the lines inside it and the functions of the same script that they call. It
runs nothing. It counts what costs time there: untyped variables in loops, containers of any type,
text building, engine calls, what may be an engine call, calls that it cannot read, node lookups, loops,
loops inside loops, allocations, pixels read and written, and the share of arithmetic and of branches.

It reads the script that runs, not the file on the disk. If the two differ, the advice says so. The
lines in the rewrite prompt are the lines that the advisor read. The advisor never loads a script. If no
script in use begins the scope, it reads the file as text and says that what ran may differ. Give each
scope a name of its own: if two places run a scope of one name, the advisor reads neither. Two branches
that begin a scope and share one `end` are one place.

The reading has limits. It reads GDScript only, and one script at a time: it does not follow a call
into another script.

**It states only what the script shows.** It takes a call for the engine's only on a class of the engine
(`PhysicsServer3D`), on an object whose type is an engine class that has the method, or on the script
itself where that extends such a class. The type can be declared (`var sprite: Sprite2D`,
`Array[Node3D]`), inferred (`:=`) or given by the engine (`mesh_instance.multimesh`). It knows a value, such
as a vector or an array, in the same way. Each other call is an **unread call**, and the advice names it:

- a call on an object with no known type, or of another script's class, such as `enemy.update()`;
- a call on the script itself, where it extends another script and does not declare the function;
- a call that runs any code, such as `call()`, `call_group()`, `emit()`, or `map()` with a callable;
- a read or a write of a variable that has a `set` or a `get`.

With an unread call, the advice never says that the path is the engine's own work, or that no change is
worth it. The marks for node lookups, pixels, `MultiMesh` writes and moved nodes count known engine calls
only. Give your variables types, and the advisor reads more.

**It counts only what it can prove.** A mark that an advice rests on has a list of conditions
(`src/modules/advisor/logic/mark_proof.h`). If the reading cannot prove one of them, it does not count the
mark. So the reading can miss a problem that is there. The main conditions are these:

- **A step by the time** (`static.time_stepped`). A variable of the script is a function of the time only if
  all of this is true:
  - Its name starts with `_`, and it has no `set`, no `get` and no `static`. A position or a rotation of a
    node never counts, because the engine, a parent or an animation can also move the node.
  - The step is in `_process` or `_physics_process`, and nothing can skip it: no `if`, no earlier `return`
    or `await`, and no `break` or `continue` in its loop. The script does not call that function itself, and
    does not name what stops it, such as `set_process`.
  - The amount is the frame's delta, times values that never change. These are numbers, constants and private,
    typed variables that only `_init` or `_ready` set.
  - No other line writes a variable of that name, and no text of the script holds the name.

  A step towards a target is no function of the time.
- **A place that comes from the time** (`static.time_placed`). Each value that the write names is such a
  variable, a loop variable, or a value that never changes. The vertex shader rests on this.
- **A list inside the same list** (`static.nested_same`). Both loops are in one function and run over one
  variable that is a container. The inner loop runs whole each time, and nothing gives the variable another
  list. A loop in a function that the outer loop calls does not count.
- **Moved nodes, pixels and instances** (`static.node_per_element`, `static.pixel_loop`,
  `static.instance_writes`). The loop's own variable says which node, pixel or instance is written. A function
  that a loop calls does not count, because each call can get the same node.
- **New objects** (`static.allocations_in_loop`). The script shows the class. A class name that the script does
  not declare, and that is not the engine's, proves nothing.
- **Arithmetic**. A `+` or a `%` counts only with a number or a vector that the reading knows.
- **The code of a lambda** counts for none of these, because the hot path may never run it.

Some marks work the other way. `static.cpu_reads_result`, `static.public_results`, `static.unread_calls`,
`static.possible_engine_calls_in_loop`, `static.loops` and `static.recursive_functions` count what may be.
A 0 there says that nothing was found in this script. It does not say that there is nothing.

These limits stay. The advice says so where it matters:

- An inner class or a script that extends the one read can have its own version of a function, and can write a
  private variable or stop the frame's function. So can another script that uses a private name.
- An animation of a scene can set a variable of the script.
- The reading does not follow a second name of the same list or object, so it can miss a reader or a writer.
- A read or a write of another object's property can run code. The reading counts it as what may be an engine
  call, not as an unread call.

It leaves out the lines of a cost scope inside the hot path, and the functions that only those lines
call, because the hot path's own time leaves them out too. Each scope is a hot path of its own.

An exported game holds no readable source, so there the advice is unknown, and
says so.

**The editor's script profiler is not a source.** Godot 4.8 has no public way for a plugin to read
it: the editor handles the profiler's messages itself and hands plugins only the messages it does
not know. Each advice says this. Scopes are the way to name a hot path.

**When there is no advice.** The view says why: no scope covers a hot path (put one around the
work), no scope that fits the finding ran on the main thread, the hot path calls code that was not read,
Capture is off, or the source cannot be read. The advisor does not guess.

## The gain

**The gain of each rewrite is not yet measured.** The gain depends on the shape of the work, the
target and the platform, so it must come from a measurement. The sample project holds
[calibration pairs](../project/calibration/README.md): typical shapes of work, each written in
GDScript, in C++ and, where one fits, as a shader. They are checked to give equal results. They are
not timed yet on any platform.

`addons/gubbins/advisor/calibration.tres` (`GubbinsCalibration`) holds the measured ratios. It ships
empty. With no ratio for a platform, the advice says that the gain is not yet measured, and gives no
number. With one, the advice gives the gain as a range. Where the smallest ratio is below 1.5, the port
is not advised.

## The rules

The advice comes from data. Each rule is a `GubbinsRewriteRule`, a text `.tres`:

| Field | What it is |
|---|---|
| `id`, `version`, `title` | A stable id, the version of the rule and its title. |
| `target` | The target it speaks for. |
| `step` | For a rule to do less work or fix the script, the kind of step. |
| `renderers` | `forward_plus`, `mobile`, `gl_compatibility`: the renderers its change can run with (none: all). |
| `renderer_reason` | The reason to give where the game runs with another renderer. |
| `when` | When it holds: an expression of the [trigger language](diagnose.md#the-trigger-language) over the hot path's figures. It is read once, so `for` and `slope` are not allowed. |
| `confidence` | How sure it is where it holds, from 0 to 1: an expression too. |
| `blockers` | What rules it out, each an expression and the reason to give. |
| `not_held_reason` | The reason to give where `when` does not hold. |
| `why` | Why it fits, with the figures filled in. If a figure that it names is not measured, the rule is not judged. |
| `gain_shape` | The calibration shape its gain is read from. |
| `guidance_id` | The guidance that states the target's fixes and what they cost. |

The figures a rule may read:

| Figures | What they are |
|---|---|
| `hot.ms`, `hot.calls`, `hot.unseen`, `hot.unchanged`, `hot.elements`, `hot.elements_a_frame`, `hot.scaling`, `hot.share_of_process` | The hot path's scope: its own time and its calls a frame, the percent of calls for unseen objects and with unchanged results, the elements a call, the elements a frame, how its own time grows with the elements, and its share of the process step (of the physics step, for a hot path that only that step runs). A call that notes no elements counts as one, but only where the script was read and shows no loop, no function that may call itself and no unread call. If not, the elements a frame are not known. The share is not known for a hot path that both steps can run, nor where nothing is drawn, as in a headless run: the engine then marks no end of the step. |
| `static.*` | What the reading of the script counted, such as `static.untyped_in_loop`, `static.engine_calls_in_loop` (known engine calls), `static.possible_engine_calls_in_loop` (what may be one), `static.unread_calls`, `static.public_results`, `static.loops`, `static.recursive_functions` (functions that may call themselves), `static.time_placed` or `static.pixel_loop`. |
| `calibration.ratio` | The measured ratio for the rule's shape, target and platform. |
| `budget.*` | The game's budgets. |

A figure that is not known makes its comparison false, so a rule never holds on a number that is
missing.

**Packs.** The shipped rules are in `addons/gubbins/advisor/rules/core/`. The Project Setting
`gubbins/advisor/packs` lists folders of your own rules, read after them. A later rule of an id
replaces the earlier one.

**The renderer.** The advisor judges for the renderer that runs. A headless run draws with none, so a
test or a tool sets `GubbinsAdvisor.renderer` to the one that it asks about.

**Areas.** `gubbins/advisor/areas` lists the areas whose findings it advises on: `cpu` and `physics`
by default.

## The rewrite prompt

**Copy rewrite prompt** builds a prompt for the recommended change from the same parts as the
finding's own prompt: the same preview, size cap, cut order, redaction and evidence bundle (see
[guide.md](guide.md#the-prompt)). There is one shipped template a target, in
`addons/gubbins/prompts/rewrite/`: `do_less_work`, `script_fix`, `gpu_compute`, `gpu_vertex`,
`gpu_fragment` and `native_cpp`. The Project Setting `gubbins/advisor/templates` is a
dictionary from a target's name to a template file of your own.

Each prompt tells the agent to do this, in order:

1. Record a capture and write the numbers down, before any change.
2. Do the steps, and measure after each one. If the finding is gone, stop.
3. Do the rewrite. A shader prompt covers the data layout, the synchronisation, the read-back and
   what to do without compute shaders. The C++ prompt covers godot-cpp for the engine's version, the
   binding, ownership, threads, and the build and export for each platform.
4. Keep the script's public API: its signals, methods and exported properties are listed.
5. Test that the old and new versions agree, and keep the old one until they do.
6. Repeat the capture, and report the numbers before and after.

## Your own source of advice

The findings view does not know the advisor. It asks the installed `GubbinsRewriteSource`, which the
advisor installs while it runs. A test or a tool can take its place with a
`GubbinsScriptedRewriteSource`:

```gdscript
var source := GubbinsScriptedRewriteSource.new()
source.install() # a view asks it from the next time that it is shown
source.set_advice(finding, GubbinsScriptedRewriteSource.STATE_READY, {
	"recommended": "Move the loop to a compute shader.",
	"steps": PackedStringArray(["Skip the props that are out of view."]),
})
source.set_prepared(finding, GubbinsEvidence.gather(finding), my_builder)
# ...
source.uninstall() # the source it replaced is back
```

Give `STATE_NOT_WORTH_IT` for advice that no change is worth making: the view shows it, and offers no
prompt. The texts are `recommended`, `strength`, `hot_path`, `gain` and `reason`, and the lists are `steps`,
`why_not` and `sources`. They are shown as they are, so give them in the player's language.

## The proofs

- The reading of a script (`tests/native/test_gdscript_reader.cpp`, `test_static_read.cpp`), on the
  source of each scene below among others. Among its cases: a call is the engine's only where the script
  shows it, a call that runs any code is not read, each mark is not counted where one of its conditions is
  not proven, and a scope inside the hot path is left out.
- The verdict on fed figures (`tests/native/test_verdict.cpp`): the target of each kind of hot path,
  a blocked port that does not win, a loop of engine calls that is not worth a port, a loop of unread
  calls, a source not read and figures not measured that are not known, a lean path whose elements do not
  vary that is not worth it, a vertex shader only for places that come from the time, a compute shader not advised for the Compatibility renderer, a port not
  advised where its ratio is too small, and an empty calibration that gives no number.
- The seven scenes of [`project/advisor/`](../project/advisor/README.md), each with a hot path that
  needs one kind of advice, run headless with fed times (`project/tests/check_advisor_scenes.gd`).
- The module (`project/tests/check_advisor.gd`): its classes and settings, the prompt it builds, the
  hot path it takes among nested scopes and a worker's, the running script read in place of its file, a
  script that the game never loaded left alone,
  and, run with the advisor switched off, that it makes and installs nothing.
- The findings view with a scripted source (`project/tests/check_findings_view.gd`): the action, the
  order of the advice, that it is asked for again only when it changes, that a hidden view has
  nothing watched, and that the text copied is the text shown.
- The templates (`project/tests/check_prompts.gd`): each has no fault, states every part of the
  advice, and leaves room for the evidence.
- The calibration pairs (`project/calibration/run_parity.gd`): each C++ version gives the result of
  its GDScript version.
- **Deferred:** the ratios of the calibration pairs on each platform, the compute and vertex versions
  run on a GPU, the gain of the advised change in each scene, and a C++ prompt followed by an agent
  up to the parity test. None of these has been run.

## Its cost

What the advisor costs a game is **not yet measured** for this version. Off, or on with no findings
view shown, it does nothing. With one shown and no finding it advises on, it holds nothing. For such
a finding it holds scope figures for one window, so the game's scopes record in that time; then
it lets go. It reads the project's scripts on the engine's worker threads, once at the first ask, and
again only the files that changed.
