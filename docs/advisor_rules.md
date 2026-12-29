# How the advisor decides

Read this page to check an advice of [the advisor](advisor.md), to change its rules, or to give it a source of your own.
Stability: **experimental** (its API may change before 1.0).

| Question | Section |
|---|---|
| What does it measure? | [What it measures](#what-it-measures) |
| What does it read in a script, and what does that prove? | [What it reads in the script](#what-it-reads-in-the-script) |
| When does it advise threads or a shader? | [The proof](#the-proof) |
| Why is there no advice? | [When there is no advice](#when-there-is-no-advice) |
| How do I change or add a rule? | [The rules](#the-rules) |
| Can my game give advice of its own? | [Your own source of advice](#your-own-source-of-advice) |

## What it measures

Each advice lists what it rests on. The first part is the cost scopes, the second a reading of the script.

The advisor measures for one window of 5 seconds. If the game runs at fewer than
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

## What it reads in the script

It finds the scope in the project's GDScript files (not in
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

**The editor's script profiler is not a source.** Godot 4.8 has no public way for a plugin to read
it: the editor handles the profiler's messages itself and hands plugins only the messages it does
not know. Each advice says this. Scopes are the way to name a hot path.

## The proof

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

## When there is no advice

The view says why: no scope covers a hot path (put one around the
work), no scope that fits the finding ran on the main thread, the hot path calls code that was not read,
Capture is off, or the source cannot be read. The advisor does not guess.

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
| `hot.ms`, `hot.calls`, `hot.unseen`, `hot.unchanged`, `hot.elements`, `hot.scaling`, `hot.share_of_process` | The hot path's scope: its own time and its calls a frame, the percent of calls for unseen objects and with unchanged results, the elements a call, how its own time grows with the elements, and its share of the process step (of the physics step, for a hot path that only that step runs). The share is not known for a hot path that both steps can run. |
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
