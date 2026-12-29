# Cost scopes: the time of your own code

A cost scope puts a native timer around a block of a game's code, from GDScript, C# or C++. Its time and its calls a frame are
figures that a Redline board shows and a Diagnose rule reads. Scopes are a part of [Capture](capture.md), and record only while
something holds the recording. Stability: **experimental** (its API may change before 1.0).

| Question | Section |
|---|---|
| How do I time my code? | [Time a block](#time-a-block) |
| When does a scope record? | [Recording](#recording) |
| How do I say which object it worked on? | [Say what a scope worked on](#say-what-a-scope-worked-on) |
| How many scopes and threads fit? | [Its room](#its-room) |
| What if an `end` is missing? | [Faults](#faults) |
| How do I use it in C++? | [Native code](#native-code) |
| Which figures does it give? | [Its figures](#its-figures) |

## Time a block

```gdscript
func _process(delta: float) -> void:
	GubbinsScope.begin(&"ai.think")
	_think(delta)
	GubbinsScope.end()
```

Godot makes no C# class for a GDExtension, so C# calls it by name. This was not tried yet:

```csharp
ClassDB.ClassCallStatic("GubbinsScope", "begin", "ai.think");
Think(delta);
ClassDB.ClassCallStatic("GubbinsScope", "end");
```

`GubbinsScope.begin(name)` opens a scope on the calling thread and `GubbinsScope.end()` closes the
innermost one open there. Scopes nest, on any thread; one thread's scopes end in the reverse order
they began. A name is a `StringName`: write it as a literal (`&"ai.think"`) or keep it in a
constant, so nothing is made a call.

## Recording

A scope records only while something holds the recording: a capture that records, a
board or a diagnosis that reads a scope figure, or the hitch recorder (so while a Redline panel or
overlay is open). While nothing holds it, every call of a scope tests one switch and returns. The
first holder starts the recording as the next frame ends, so the first frame recorded is whole; the
last holder to let go stops it at once. `GubbinsScope.is_recording()` says whether it records now.

While it records, a scope costs its thread and the frame together about 0.15 µs, so 1,000 scopes a frame take
about 0.15 ms. While nothing records, the two calls take less than 0.05 µs. This is the editor's build of the
library on one desktop computer, called from GDScript. The time between the two calls has a part of this cost in it.

## Say what a scope worked on

A scope can say what it worked on. Four calls carry a note:

| Call | What it notes |
|---|---|
| `GubbinsScope.begin_for(name, subject)` | Opens the scope `name` as `begin` does, for the object `subject` (null for none). Only the object's instance id is kept. |
| `GubbinsScope.elements(count)` | The innermost open scope works on `count` elements. The last count given stands. |
| `GubbinsScope.end_with(result)` | Closes the scope as `end` does, and keeps the hash of `result` (`Variant.hash`). The hash is taken on the calling thread, after the scope's time is taken. |
| `GubbinsScope.end_with_hash(result_hash)` | The same, with a hash your code makes. Native code uses it, so it makes no `Variant`. |

```gdscript
func think(enemy: Enemy, neighbours: Array[Enemy]) -> void:
	GubbinsScope.begin_for(&"ai.think", enemy)
	GubbinsScope.elements(neighbours.size())
	var target := _nearest(enemy, neighbours)
	GubbinsScope.end_with(target)
```

The figures `scope.<name>.unseen`, `.unchanged`, `.elements` and `.scaling` read the notes (see
[Its figures](#its-figures)). While nothing holds the recording, each of
these calls tests the same switch and returns: no hash is taken. The [advisor](advisor.md) reads these
figures to say which rewrite a scope's work needs.

## Its room

While it records, each name is interned once into a table of 255 names (every later name is
counted under one shared name, `(other scopes)`, and the first is reported). Each thread is given,
on its first scope, a place with its own stack of 64 open scopes and its own ring of 16,384 finished
spans of 40 bytes (640 KiB), made the first time the place is used and kept for the next thread that
takes it. Up to 64 threads record at once; a thread that ends gives its place back, and a thread
refused for want of one asks again on its next scope once a place has been given back (until then it
records nothing and its scopes take no lock). A scope takes a lock only in two cases: a thread's
first scope (or a refused thread's first after a place is given back), and the first begin of a
name, on any thread, while the table still keeps new names' keys (512 of them, those past the 255
names included); once 512 are kept, every new name counts under `(other scopes)` with no lock. Every
other begin finds its name with no lock and no allocation. The main thread drains every thread's
ring once a frame, as the sampler closes the frame (no second clock), into each name's time and
calls for the frame, every thread together. For a name whose note figures are read, it also works
out there what each call noted: whether its object was seen (once an object a frame) and whether its
result changed since its last call. The tables it does this in are made when the first note figure is
held and let go with the last. They have a fixed size: 8,192 objects a frame and 16,384 results kept. A scope nested in one of its own name adds its call, not its time again.

## Faults

Each is kept (`GubbinsScope.get_faults()`) and reported once. `left_open`
is the list of the scopes' names, `names_overflowed` and `notes_overflowed` are true or false, and the
rest are counts:

| Fault | What happens |
|---|---|
| `end` with no scope open on its thread | Nothing is closed. On the main thread, where a recording starts as a frame ends with no scope open, it is counted (`unmatched_ends`). On any other thread it may close a scope begun before the recording started (with the recording's own scopes begun and ended inside it), so it is passed over for the whole recording, never counted. |
| A scope still open on the main thread as a frame ends | Reported once a name (`left_open`); it is recorded when it ends. |
| More than 64 scopes open at once on one thread | The deeper ones are not recorded (`too_deep`); their ends are matched. |
| More than 16,384 spans finished by one thread in one frame | The rest of that frame's are dropped (`dropped_spans`). |
| More than 64 threads recording at once | A thread refused a place records nothing until a place is given back (`threads_refused` counts each refusal). |
| More than 255 names | Later names are counted under `(other scopes)` (`names_overflowed`). |
| More than 8,192 objects in one frame, or more than 16,384 results to compare, by names whose note figures are read | The rest are not noted (`notes_overflowed`); the calls and their times are recorded. |

`GubbinsScope.get_names()` lists every name interned so far.

## Native code

Another GDExtension built on godot-cpp includes the shipped helper,
`addons/gubbins/include/gubbins_scope.hpp` (add that folder to its include path):

```cpp
#include "gubbins_scope.hpp"

void Swarm::step() {
	static const godot::StringName STEP("swarm.step");
	const gubbins::Scope scope(STEP); // ends as it goes
	...
}
```

`gubbins::Scope` begins as it is made and ends as it goes; `gubbins::Scope::begin(name)` and
`gubbins::Scope::end()` serve a block a scope object cannot span. The notes are there too:

```cpp
static const godot::StringName THINK("ai.think");
gubbins::Scope scope(THINK, this);            // begin_for
scope.elements(static_cast<int64_t>(neighbours.size()));
...
scope.result(static_cast<int64_t>(target_id)); // a hash of the result, given to end_with_hash as it ends
```

`Scope::begin_for`, `Scope::elements` and `Scope::end_with_hash` are the static forms. The helper
resolves the bound static methods of `GubbinsScope` it calls (`begin`, `begin_for`, `elements`,
`end`, `end_with_hash`) once, on the first scope, through godot-cpp's ClassDB method binds (by the
hashes of their signatures), and calls them with no `Variant`. Where godotGubbins is not loaded, or
was built without its capture module or as another version, it warns once and every scope does
nothing. `GubbinsScope.is_native_helper_bound()` says whether the helper finds the methods on the
running engine.

## Its figures

The capture module adds two families to the figure catalogue:

| Figure | What it is |
|---|---|
| `scope.<name>` | The scope's time a frame, in milliseconds, every thread together: the mean of the last 1,200 frames recorded. |
| `scope.<name>.own` | The scope's own time a frame on the main thread, in milliseconds: its time less the time of the scopes nested inside it, the mean of the same frames. It reads nothing for a scope that ran only on other threads. |
| `scope.<name>.calls` | Its calls a frame, the mean of the same frames. |
| `scope.<name>.active` | Its time in a frame that ran it, in milliseconds: the mean of those among the same frames. Use it for code that does not run in each frame, such as physics. It reads nothing while none of them ran it. |
| `scope.<name>.worst` | Its longest time in one of the same frames, in milliseconds. |
| `scope.<name>.unseen` | The percent of its calls whose object was unseen as their frame ended, of the calls whose object was judged, over the same frames. |
| `scope.<name>.unchanged` | The percent of its calls that ended with the result they had the last time they ran, of the calls that ended with a result, over the same frames. |
| `scope.<name>.elements` | The mean elements a call, of the calls that gave them, over the same frames. |
| `scope.<name>.scaling` | How its own time grows with its elements: the slope of the log of a call's own time on the log of its elements, over its last 1,200 calls on the main thread that gave both. The time of the scopes nested inside it is left out. It reads nothing for a scope that ran only on other threads. 0 does not grow, 1 is linear, 2 is quadratic. |
| `hitches` | The hitches the hitch recorder recorded in the last 60 seconds. |

A Redline layout or pin names one as it names any figure, and a Diagnose trigger reads one
(`scope.ai.think > 2ms for 3s`, `hitches > 3`). Reading one holds the recording, so a board that
shows a scope or a diagnosis whose rules read one turns scopes on while it is held, and the last to
let go turns them off. The windows and the notes of a scope are kept only while a reader holds a
figure of it, so a later recording does not pay for them. A figure reads nothing (unmeasured) before
a frame is recorded, and while no scope of its name has ever begun: to name a figure does not add
the name to the table. A name that ends in one of these suffixes reads as that figure of the name
before it. Reading `hitches` holds
nothing: it reads unmeasured while no panel or overlay holds the hitch recorder, so a rule never
turns the recorder on. The shipped full layout shows it on its Frames tab.

### What is unseen

An object is unseen when it is one of these:

- freed;
- a node out of the scene tree, or hidden in it;
- a `Node3D` with nothing in view of its viewport's camera: every visual of it and its descendants is
  outside the camera's frustum or past its `visibility_range_end`. A `Node3D` that draws nothing is
  judged by its origin;
- a `CanvasItem` with nothing in view: all that it and its descendants draw is outside its viewport's
  visible rectangle. A `Control` is judged by its rectangle, a sprite by its frame, a polygon or a
  line by its points, a mesh by its box, and a `GPUParticles2D` by its `visibility_rect`. A
  `CanvasItem` that draws nothing is judged by its origin.

Some objects are not judged, and their calls count in neither part of the percent: an object that is
not a node, a node that is neither a `Node3D` nor a `CanvasItem`, a `Node3D` in a viewport with no
camera, and a node with more than 63 descendants when none of the first 64 nodes is in view.

Some 2D items do not say where they draw. An object with one of these is not judged, unless another
part of it is in view:

- an item that draws by hand (`_draw`, or a function connected to its `draw` signal) and whose known
  rectangle is out of view, unless it is a `Control` with `clip_contents` on;
- a tile map, a `CPUParticles2D`, a 2D light or occluder, a `CanvasGroup`, a `TouchScreenButton`, or a
  class of an extension;
- a `Polygon2D` that is inverted or has a skeleton, a `Line2D` with a width curve, and either one with
  more than 1,024 points;
- an item in a `Parallax2D` or a `ParallaxLayer` that repeats, or in a `Control` with a visual-only
  offset transform.

Only the camera of the object's own viewport is asked: an object another viewport also draws can
read as unseen.

### What is unchanged

A result is compared with the last result of the same name and object,
however many frames ago that call ran. So work in the physics step reads right at any frame rate,
and so does work that runs once every few frames. A frame can run several physics steps: each is
compared with the step before it. A first result counts as changed.

A call with no object is compared with the call of the same place among the name's calls of its step
(the first, the second, and so on). The process step and the physics step count apart. On a worker
thread, the place is the place among the frame's calls, so name the object where the order can
change.

Capture keeps the results of 16,384 calls. The result of a freed object is dropped. While more than
half of the room is in use, a result not seen again for 1,200 frames is dropped too.

### What is unknown

A note figure reads nothing (unmeasured) while no call noted what it reads. The
scaling is also unknown under 32 calls, or while the most elements are fewer than twice the fewest.
A call of no elements, or one shorter than a microsecond, is left out of the scaling.
