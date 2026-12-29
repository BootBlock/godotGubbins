# Advisor: which rewrite a hot path needs

The advisor looks at the hot path behind a finding and says what to change: do less work, fix the
script, or move the work to C++, to worker threads or to a shader. It says why, how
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
   [Cost scopes](capture.md#cost-scopes)). Note the elements of a scope that loops over them: some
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

The last four need [a proof](#the-proof). Their time must also grow in line with their elements, so their scope must
note its elements, and the number must vary.

A hot path can need more than one change. The advice then gives **steps**: first the ways to do less
work, then the script fixes. After the steps it recommends one rewrite, if one fits. A rewrite that rests on a proof
goes before C++. If none fits, it recommends the step it is most sure of. It gives no advice whose
confidence is below `gubbins/advisor/maybe_confidence`.

**From a script**, `GubbinsAdvisor.get_shared().advise(finding)` gives the advice of a finding that a view
shows (a `GubbinsAdvice`), and `advise_figures(hot_path, figures, script)` judges figures of your own.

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

## The evidence

Each advice lists what it rests on.

**1. The cost scopes.** The advisor measures for one window of 5 seconds. If the game runs at fewer than
10 frames a second, the window is longer, so that it holds sufficient frames. In the first second it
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
text building, engine calls, calls that it cannot read, node lookups, loops,
loops inside loops, allocations, and the share of arithmetic and of branches.

It reads the script that runs, not the file on the disk. If the two differ, the advice says so. The
lines in the rewrite prompt are the lines that the advisor read, 120 at most. The advisor never loads a script. If no
script in use begins the scope, it reads the file as text and says that what ran may differ. Give each
scope a name of its own: if two places run a scope of one name, the advisor reads neither. Branches that each
begin a scope are one place if one `end` can close them all. An early `end` before a `return` changes nothing.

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
worth it. The marks for node lookups and moved nodes count known engine calls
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
  - No other line writes a variable of that name, except in `_init` or `_ready`, and no text of the script holds
    the name.

  A step towards a target is no function of the time.
- **A list inside the same list** (`static.nested_same`). Both loops are in one function and run over one
  variable that is a container. The inner loop runs whole each time, and nothing gives the variable another
  list. A loop in a function that the outer loop calls does not count.
- **Moved nodes** (`static.node_per_element`). The loop's own variable says which node is moved. A function
  that a loop calls does not count, because each call can get the same node.
- **New objects** (`static.allocations_in_loop`). The script shows the class. A class name that the script does
  not declare, and that is not the engine's, proves nothing.
- **Arithmetic**. A `+` or a `%` counts only with a number or a vector that the reading knows.
- **The code of a lambda** counts for none of these, because the hot path may never run it.

Some marks work the other way. `static.cpu_reads_result`, `static.unread_calls`, `static.loops` and
`static.recursive_functions` count what may be.
A 0 there says that nothing was found in this script. It does not say that there is nothing.

These limits stay. The advice says so where it matters:

- An inner class or a script that extends the one read can have its own version of a function, and can write a
  private variable or stop the frame's function. So can another script that uses a private name.
- An animation of a scene can set a variable of the script.
- The reading does not follow a second name of the same list or object, so it can miss a reader or a writer.
- A read or a write of another object's property can run code. The reading does not count it as an unread call.
- `has()` and `erase()` go over an array, but find an entry of a `Dictionary` by its key. Where the script does not show
  which of the two it is, the call counts as a loop. Give the variable a type.

It leaves out the lines of a cost scope inside the hot path, and the functions that only those lines
call, because the hot path's own time leaves them out too. Each scope is a hot path of its own.

### The proof

For worker threads and shaders, counts are not enough: one missed line can make the advice wrong. So the advisor
accepts a hot path only if it knows the effect of every statement and the type of every value in it. Anything that it
does not know ends the proof. The sources of the advice name the line where the proof stops. So the advisor
can miss a loop that could move, but the proof itself does not rest on a guess.

The hot path must have one outer loop over a count that starts at 0 or later. In it are only local variables,
branches, more loops, the maths functions, functions of the same script that keep to these rules, and writes to
elements of packed arrays or to the pixels of a new image. After the loop, the hot path may give the new array or
image to the drawing, or keep the array in a variable of the script that has no setter. Each turn may write and
read only its own elements, such as `out[i]` or `out[i * 12 + 3]`. Two arrays of one type may be the same array, so
the rule is for both.

The proof has limits, and the advice names those that apply:

- It holds only while no other code uses the script's variables that the hot path reads or writes.
- A script that extends the one read can replace a function that the hot path calls.
- It does not check that the loop writes every element of a buffer.

The types often need the engine: see [Types](#the-rules). Without them the advice says that nothing is proven, and names
the setting.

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
GDScript and in C++. They are checked to give equal results. They are
not timed yet on any platform.

`addons/gubbins/advisor/calibration.tres` (`GubbinsCalibration`) holds the measured ratios. Each entry has a
`shape`, a `target`, a `platform`, the `low` and the `high` ratio, and the `engine`, `measured_on` and `method` of
the measurement. An entry that lacks one is reported and left out. The file ships empty. With no ratio for a
platform, the advice says that the gain is not yet measured, and gives no number. With one, the advice gives the
gain as a range. Where the smallest ratio is below 1.5, the port is not advised.

## The rules

The advice comes from data. Each rule is a `GubbinsRewriteRule`, a text `.tres`:

| Field | What it is |
|---|---|
| `id`, `version`, `title` | A stable id, the version of the rule and its title. |
| `target` | The target it speaks for. |
| `step` | For a rule to do less work or fix the script, the kind of step. |
| `when` | When it holds: an expression of the [trigger language](diagnose.md#the-trigger-language) over the hot path's figures. It is read once, so `for` and `slope` are not allowed. |
| `confidence` | How sure it is where it holds, from 0 to 1: an expression too. |
| `blockers` | What rules it out, each a `GubbinsRewriteBlocker`: an expression (`when`), the `reason` to give, and `engine_bound` where the reason is that the time is the engine's own. |
| `not_held_reason` | The reason to give where `when` does not hold. |
| `why` | Why it fits, with the figures filled in. If a figure that it names is not measured, the rule is not judged. |
| `gain_shape` | The calibration shape its gain is read from. |
| `guidance_id` | The guidance that states the target's fixes and what they cost. |
| `enabled` | Whether it is used by default. |

The figures a rule may read:

| Figures | What they are |
|---|---|
| `hot.ms`, `hot.calls`, `hot.unseen`, `hot.unchanged`, `hot.elements`, `hot.scaling`, `hot.share_of_process` | The hot path's scope: its own time and its calls a frame, the percent of calls for unseen objects and with unchanged results, the elements a call, how its own time grows with the elements, and its share of the process step (of the physics step, for a hot path that only that step runs). The share is not known for a hot path that both steps can run, nor where nothing is drawn, as in a headless run: the engine then marks no end of the step. |
| `static.*` | What the reading of the script counted, such as `static.untyped_in_loop`, `static.engine_calls_in_loop` (known engine calls), `static.unread_calls`, `static.loops` or `static.recursive_functions` (functions that may call themselves). |
| `proof.worker`, `proof.compute`, `proof.vertex`, `proof.fragment` | 1 where [the proof](#the-proof) holds. Else it is not known. It is never 0. |
| `calibration.ratio` | The smallest measured ratio for the rule's shape, target and platform. |
| `budget.*` | The game's budgets. |

A figure that is not known makes its comparison false, so a rule never holds on a number that is
missing.

**Packs.** The shipped rules are in `addons/gubbins/advisor/rules/core/`. The Project Setting
`gubbins/advisor/packs` lists folders of your own rules, read after them. A later rule of an id
replaces the earlier one. The Project Setting `gubbins/advisor/overrides` is a dictionary from a rule's id to `off`
or `on`. `GubbinsAdvisor.get_problems()` lists each fault of a rule, an override or the calibration.

**Areas.** `gubbins/advisor/areas` lists the areas whose findings it advises on: `cpu` and `physics`
by default.

**Types.** A script does not always write the type of a value. With `gubbins/advisor/read_types` on, the
advisor asks the engine for the types it needs. It starts the engine a second time, with no window, and
gives it a copy of the script that cannot run. The answers are kept while the game runs, until the script changes.
The advisor waits two minutes at most for them.

The setting is off by default, because code of your project can run in that second process:

- The engine compiles the scripts of the scenes that your script preloads. Their `_static_init` then runs.
- It can also compile the scripts of your autoloads, and then their `_static_init` runs too. The
  autoloads themselves are not made, so their `_ready` does not run.

Turn it on only if each `_static_init` in your project can safely run twice. It needs an editor build of the
engine, on a computer.

## The rewrite prompt

**Copy rewrite prompt** builds a prompt for the recommended change from the same parts as the
finding's own prompt: the same preview, size cap, redaction and evidence bundle (see
[guide.md](guide.md#the-prompt)). Each template has a cut order of its own. There is one shipped template a target, in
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

## Your own source of advice

The findings view does not know the advisor. It asks the installed `GubbinsRewriteSource`, which the
advisor installs while it runs. A test or a tool can take its place with a
`GubbinsScriptedRewriteSource`:

```gdscript
var source := GubbinsScriptedRewriteSource.new()
source.install() # a view asks it from the next time that it is shown
source.set_advice(finding, GubbinsScriptedRewriteSource.STATE_READY, {
	"recommended": "Move the loop to C++.",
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
  vary that is not worth it, a port not
  advised where its ratio is too small, and an empty calibration that gives no number.
- The proof (`tests/native/test_kernel_check.cpp`), with the types given by the test: each kind of kernel, each thing
  that ends a proof, and each scene for a proof beside its near copy, which must fail it.
- The question to the engine for the types, and the reading of its answers (`tests/native/test_type_probe.cpp`,
  `project/tests/check_read_types.gd`): among others, that the copy never runs, and that the `_static_init` of an
  autoload that it names or preloads does not run.
- The first four scenes of [`project/advisor/`](../project/advisor/README.md), each with a hot path that
  needs one kind of advice, run headless with fed times (`project/tests/check_advisor_scenes.gd`).
- The module (`project/tests/check_advisor.gd`): its classes and settings, the prompt it builds, the
  hot path it takes among nested scopes and a worker's, the running script read in place of its file, a
  script that the game never loaded left alone,
  and, run with the advisor switched off, that it makes and installs nothing.
- The findings view with a scripted source (`project/tests/check_findings_view.gd`): the action, the
  order of the advice, that it is asked for again only when it changes, that a hidden view has
  nothing watched, and that the text copied is the text shown.
- The templates (`project/tests/check_prompts.gd`): each has no fault, states every part of the
  advice, and leaves room for the evidence. The prompt of each target equals its reviewed file.
- The calibration pairs (`project/calibration/run_parity.gd`): each C++ version gives the result of
  its GDScript version.
- **Deferred:** the ratios of the calibration pairs on each platform, the gain of the advised change in each
  scene, and a C++ prompt followed by an agent up to the parity test. None of these has been run.

## Its cost

What the advisor costs a game is **not yet measured** for this version. Off, or on with no findings
view shown, it does nothing. With one shown and no finding it advises on, it holds nothing. For such
a finding it holds scope figures for one window, so the game's scopes record in that time; then
it lets go. It reads the project's scripts on the engine's worker threads, once at the first ask, and
again only the files that changed.
