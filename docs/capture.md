# Capture: cost scopes, captures and their export

Capture times your own code and records the running game for later study. **Cost scopes** put a
native timer around a block of a game's code, from GDScript, C# or C++; their time and calls a frame
are figures a Redline board shows and a Diagnose rule reads. A **capture** records the game frame by
frame (each frame's parts, the counters a board reads, and every scope span on every thread) into
storage sized once, and the **capture writer** exports it as CSV (PresentMon-style columns), JSON
and a Chrome trace that opens in Perfetto and chrome://tracing.
Stability: **experimental** (its API may change before 1.0).

With the Project Setting `gubbins/modules/capture/enabled` off (or `GUBBINS_MODULE_CAPTURE=OFF` at
build time) it does nothing at all: no scope records, no capture starts, no file is written, and no
scope figure resolves (a layout or a rule that names one leaves it out quietly,
`GubbinsFigures.get_missing_module`), and no board holds the hitch recorder. On, it still does
nothing until something holds the recording: past its call (the engine's call of a bound static
method from GDScript or C#), a scope then costs one branch.

## Cost scopes

```gdscript
func _process(delta: float) -> void:
	GubbinsScope.begin(&"ai.think")
	_think(delta)
	GubbinsScope.end()
```

```csharp
GubbinsScope.Begin("ai.think");
Think(delta);
GubbinsScope.End();
```

`GubbinsScope.begin(name)` opens a scope on the calling thread and `GubbinsScope.end()` closes the
innermost one open there. Scopes nest, on any thread; one thread's scopes end in the reverse order
they began. A name is a `StringName`: write it as a literal (`&"ai.think"`) or keep it in a
constant, so nothing is made a call.

**Recording.** A scope records only while something holds the recording: a capture that records, a
board or a diagnosis that reads a scope figure, or the hitch recorder (so while a Redline panel or
overlay is open). While nothing holds it, every call of a scope tests one switch and returns. The
first holder starts the recording as the next frame ends, so the first frame recorded is whole; the
last holder to let go stops it at once. `GubbinsScope.is_recording()` says whether it records now.

**Notes.** A scope can say what it worked on. Four calls carry a note:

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
[Scope and hitch figures](#scope-and-hitch-figures)). While nothing holds the recording, each of
these calls tests the same switch and returns: no hash is taken. The [advisor](advisor.md) reads these
figures to say which rewrite a scope's work needs.

**While recording**, each name is interned once into a table of 255 names (every later name is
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

**Faults never stop the game.** Each is kept (`GubbinsScope.get_faults()`) and reported once. `left_open`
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

### Native code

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

## Scope and hitch figures

The capture module adds two families to the figure catalogue:

| Figure | What it is |
|---|---|
| `scope.<name>` | The scope's time a frame, in milliseconds, every thread together: the mean of the last 1,200 frames recorded. |
| `scope.<name>.own` | The scope's own time a frame on the main thread, in milliseconds: its time less the time of the scopes nested inside it, the mean of the same frames. It reads nothing for a scope that ran only on other threads. |
| `scope.<name>.calls` | Its calls a frame, the mean of the same frames. |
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

**What is unseen.** An object is unseen when it is one of these:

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

**What is unchanged.** A result is compared with the last result of the same name and object,
however many frames ago that call ran. So work in the physics step reads right at any frame rate,
and so does work that runs once every few frames. A frame can run several physics steps: each is
compared with the step before it. A first result counts as changed.

A call with no object is compared with the call of the same place among the name's calls of its step
(the first, the second, and so on). The process step and the physics step count apart. On a worker
thread, the place is the place among the frame's calls, so name the object where the order can
change.

Capture keeps the results of 16,384 calls. The result of a freed object is dropped. While more than
half of the room is in use, a result not seen again for 1,200 frames is dropped too.

**What is unknown.** A note figure reads nothing (unmeasured) while no call noted what it reads. The
scaling is also unknown under 32 calls, or while the most elements are fewer than twice the fewest.
A call of no elements, or one shorter than a microsecond, is left out of the scaling.

## The capture

```gdscript
var capture := GubbinsCapture.new()
capture.start()
# ... play the part of the game to study ...
capture.stop()
var writer := GubbinsCaptureWriter.new()
writer.write(capture)
print(await writer.written) # The file names, and the error.
```

`GubbinsCapture.start()` sizes its storage once, from `max_frames` and `max_spans` (the Project
Settings `gubbins/capture/max_frames`, 3600 by default, and `gubbins/capture/max_spans`, 262144),
and never grows it (a span takes 48 bytes: its own 40, and its thread). It then holds the sampler,
the probes its counters read and the recording, only while it records. Each frame it keeps:

- the frame's parts, from the sampler's own record of the frame: the frame (from one process mark to
  the next), physics, process, draw and work (physics, process and draw together), and where each
  lay in time;
- the counters a board reads (`GubbinsCapture.get_counter_ids()`), each by its figure id:
  `nodes_processing`, `nodes`, `orphan_nodes`, `objects`, `draw_calls`, `primitives`,
  `static_memory`, `video_memory`, and the pipeline compiles `compiles_canvas`, `compiles_mesh`,
  `compiles_surface`, `compiles_draw` and `compiles_specialisation` (counts since the game started).
  `nodes_processing` comes from the census's walk of the tree every two seconds;
- every scope span finished in the frame, on any thread, with its thread.

Set `gpu_passes` (or the Project Setting `gubbins/capture/gpu_passes`, off by default) to keep each run
of each pass on the GPU too, at most `max_spans` of them, where the renderer has a rendering device and
the GPU passes module runs (see [gpu_passes.md](gpu_passes.md)). `get_gpu_frame_count()` gives the
frames that have them. The GPU's times come two or three frames late, so the last frames of a capture
have none. A frame whose passes do not fit is left out and counted (`get_dropped_gpu_frames()`), and the
capture goes on.

When either store is full the capture stops itself, emits `stopped(reason)`, warns once and keeps the
reason (`get_stop_reason()`: `STOP_FRAMES_FULL` or `STOP_SPANS_FULL`; `STOP_ASKED` after `stop()`). A
frame whose spans do not fit is not kept, so every frame a capture keeps is whole. `stop()` ends it
at once. Set `max_frames`, `max_spans` and `gpu_passes` before `start()`: a capture that records refuses
a change. `get_frame_count()`, `get_span_count()`, `get_scope_names()`, `get_scope_calls(name)`,
`get_threads()` and `get_dropped_spans()` describe what it kept. Starting it again records afresh.

**Captures at once.** A second capture may start while one records: each holds the recording (the
recording is reference-counted, as a probe is) and keeps its own frames, so stopping one never stops
the other. A capture that starts while the recording is already on keeps the next frame that closes.

## The hitch recorder

The hitch recorder catches the frames around a spike as they happen, so a hitch can be studied
after it has passed. It runs only while held, and Redline's panel and overlay hold the game's one
(`GubbinsHitchRecorder.get_shared()`) while they are open, where the Project Setting
`gubbins/capture/hitches` is on (the default): with both closed, the setting off or Capture off, it
holds nothing and does nothing. While held it holds the cost scopes' recording, the sampler and the
counters' probes, as a capture does.

```gdscript
var recorder := GubbinsHitchRecorder.get_shared()
var writer := GubbinsCaptureWriter.new()
recorder.hitch_recorded.connect(func(hitch: GubbinsHitch) -> void:
	print(hitch.get_frame_ms(), " ms in ", hitch.get_scene_path(), ": ", hitch.get_top_scopes())
	writer.write_hitch(hitch))
```

**Detection.** A frame is a hitch when its frame time (from one process mark to the next) is more
than both `gubbins/capture/hitch_factor` times the median frame time (2.5 by default) and the median
plus `gubbins/capture/hitch_min_ms` (8 ms), so neither a slow game's frame at twice its median nor a
fast game's jump of a few milliseconds is one. The median is the rolling median of the 120 frames
before the frame judged (two seconds at 60 frames a second), within one histogram bin (0.05 ms below
100 ms) of the exact figure, and a hitch frame joins it as any frame does. No frame is judged until
those 120 frames are recorded (the warm-up, `is_warmed_up()`), each time the recorder is held
afresh. A run of consecutive hitch frames is one hitch; its peak is the run's longest frame.

**Context.** Every frame recorded goes into a pre-roll sized once: the newest
`gubbins/capture/hitch_pre_roll` frames (120), each with what a capture keeps (its parts, the 13
counters and its scope spans). A hitch keeps, as one capture record, the pre-roll's frames before it,
its run and the `gubbins/capture/hitch_post_roll` frames after it (30), and is
recorded (`hitch_recorded(hitch)`, after the frame that ends it) once its post-roll has passed. The
record has room for a run of 60 frames. A longer run takes the room that the other two parts leave, and
the hitch is recorded when the record is full. A
hitch frame in a post-roll ends it there and opens the next hitch. Of
`gubbins/capture/hitch_max_spans` spans a hitch keeps (8,192), at most half go to its pre-roll (the
newest frames whose spans fit; older ones are left out), and the rest to its run and post-roll; a
frame's spans past the pre-roll's half are dropped (the frame kept), and a frame whose spans pass the
hitch's room ends the hitch before it (`get_dropped_spans()` counts what was dropped). When the last
board closes, a hitch still open is recorded with the frames it has. The recorder
keeps the last `gubbins/capture/hitch_keep` hitches (16), the oldest replaced; their storage is made
at the first hold and reused, unless a `GubbinsHitch` your code still holds keeps a hitch's frames:
the slot then takes a spare record, never made in a frame's recording. Spares are made when hitches
are handed to your code (in the announcement or `get_hitches()`), one for each of the next two slots
to open whose hitch your code holds (at most two: no hitch can open in a slot further on before the
next announcement), and let go of at the next announcement or `get_hitches()` once no longer
needed. `get_hitches()` lists the hitches, oldest first, and `clear()` forgets them; they stay
readable after the boards close. Changing a hitch setting takes effect at the next hold, and forgets
the hitches kept.

**What a hitch says** (`GubbinsHitch`, and `to_dictionary()`):

| Getter | What it is |
|---|---|
| `get_frame()` | The sampler's count of frames timed at its peak frame. |
| `get_first_frame()` | The same count at its run's first frame, the frame first judged a hitch. A post-roll cut short by the next hitch ends at that hitch's first frame. |
| `get_time_s()` | Its peak frame's start, in seconds from the engine's start. |
| `get_frame_ms()`, `get_work_ms()` | Its peak frame's time and work. |
| `get_median_frame_ms()`, `get_median_work_ms()` | The medians its first frame was judged against. |
| `get_largest_part()` | Its peak frame's largest part: `physics`, `process`, `draw`, or `wait` (the frame past its work). |
| `get_top_scopes()` | Its peak frame's five costliest scopes: `name`, `ms` (every thread together) and `calls`. |
| `get_counter_changes()` | The counters that changed over it (from the frame before its run to its run's last frame), the pipeline compiles first: `id`, `before`, `after`. |
| `get_scene_path()` | The `res://` path of the scene that was current as it began. |
| `get_pre_roll_frames()`, `get_run_frames()`, `get_post_roll_frames()`, `get_frame_count()` | Its frames. |
| `get_dropped_spans()` | Spans of its run and post-roll not kept. |

**On Redline.** Each board's graphs mark every hitch kept at its peak frame, with a line in the
palette's `bad` colour behind the series. The marks are a row of the graph's own samples, written as
the graph draws at its rate, so they cost no draw call and no work between draws. In the panel, the
tooltip over a marker names the hitch's frame time against the median, its largest part and its
costliest scope.

## The export

`GubbinsCaptureWriter.write(capture, formats)` writes a stopped capture (one that records still is
refused) to `user://gubbins/captures/capture-<yyyymmdd>-<hhmmss>` (UTC; `-2`, `-3` and so on where an
export of that name exists), and `write_hitch(hitch, formats)` a hitch's frames to
`hitch-<yyyymmdd>-<hhmmss>` there, its summary in the export's summary as `hitch`, in any of `FORMAT_CSV`, `FORMAT_JSON` and `FORMAT_TRACE` (`FORMAT_ALL` by
default), and answers that name without its extension. The snapshot is taken on the calling thread
(the capture's record is shared, never copied, and a later `start` records into a record of its own);
the text, the redaction and the writing run on the engine's `WorkerThreadPool`, so no frame waits on
the disk. `written(file_names, error)` is emitted on the main thread once every file is written (or
one failed), with the file names, never paths. Keep the writer until then: a writer that is let go
holds the main thread until its files are written, and emits nothing. `is_writing()` says whether an
export is still to be announced, and `wait()` waits for every one, for a tool or a check. The
evidence bundles of Guide are written the same way (one unit of the core does both).

Times count from the capture's origin: its first frame's start, or an earlier span's.

### CSV (`.csv`)

One row a frame, oldest first. PresentMon's own column names where the meaning matches exactly, the
suite's own for the rest:

| Column | What it is |
|---|---|
| `Frame` | The frame's index in the capture, from 0. |
| `TimeInSeconds` | The frame's start, in seconds from the capture's origin (6 places). |
| `MsBetweenPresents` | The frame, from one process mark to the next, in milliseconds (3 places). |
| `MsCPUBusy` | The frame's work: physics, process and draw on the main thread, its wait for the pace left out. |
| `MsPhysics` | The frame's physics steps. |
| `MsProcess` | The frame's process step: scripts and nodes. |
| `MsDraw` | The frame's draw, on the main thread. |
| `<counter id>` | One column a counter, in the order above, in its fewest digits; empty where it was not read. |
| `Scope:<name>` | For each scope name the capture has (in the order they were first interned): its time in the frame, every thread together, in milliseconds. |
| `Scope:<name>:Calls` | Its calls in the frame. |

A heading with a comma, a quote or a line break is quoted, as RFC 4180 says.

### JSON (`.json`)

One object: `summary`, `counters` (each counter's id, in order), `scopes` (each scope name the
capture has) and `frames`, one object a frame, oldest first: `frame`, `time_s`, `frame_ms`,
`work_ms`, `physics_ms`, `process_ms`, `draw_ms`, `counters` (by id; null where not read) and
`scopes` (each name the frame had: `ms` and `calls`). The summary holds `suite_version`,
`environment` (the engine's version, the renderer, the platform, and the hardware as classes: the
processor's vendor and logical cores, the graphics adapter's vendor and whether it is integrated, the
memory's tier; never a model, a serial or a machine's name; while a headset's session runs, also the
headset's runtime, model and refresh rate) and `capture` (`frames`, `spans`,
`max_frames`, `max_spans`, `stopped`, `dropped_spans`, `threads`, `scopes`, `counters`,
`gpu_frames`, `dropped_gpu_frames` and `gpu_passes`).

### Chrome trace (`.trace.json`)

The Trace Event Format's JSON object form: `traceEvents`, `displayTimeUnit` (`ms`) and `otherData`
(the summary above). Every time is in microseconds from the capture's origin; every event has
`name`, `ph`, `ts`, `pid` (1) and `tid`.

| Event | `ph` | What it is |
|---|---|---|
| `process_name` | `M` | The process's name. |
| `thread_name`, `thread_sort_index` | `M` | Each thread's name and order: `Frames` (`tid` 1), then each thread a span ran on (`tid` 2 is the main thread, then `Thread <n>`). |
| `Frame` | `X` | A frame, on the `Frames` thread, with `dur` and its index in `args.frame`. |
| `Process`, `Draw`, `Physics` | `X` | The frame's parts within it, on the same thread; a part the frame did not have is left out. |
| A scope's name | `X` | A span, on its thread, `cat` `scope`, with `dur` and its depth in `args.depth`. |
| A GPU pass's path | `X` | One run of the pass, `cat` `gpu`, on the `GPU` thread (`tid` 1000), with `dur` and its exact length in milliseconds in `args.ms`. A run that overlaps another without lying inside it is on `GPU 2`, and so on. |
| A counter's id | `C` | The counter's value at the frame's start, in `args.value`; left out where it was not read. |

The metadata comes first; then every event in `ts` order, and at one `ts` the longer `X` event first,
then the counters. On one thread an `X` event inside another ends no later than it. The frame's parts
are drawn on a thread of their own, so a scope that spans a frame's end never breaks their nesting.

The GPU's clock and the processor's do not count from the same moment. The runs of a frame therefore
start where the render thread began to draw the frame, or where the runs of the frame before end,
whichever is later. Inside a frame each run is where the GPU timed it.

`tools/trace_check.py <file>` checks the form of a trace: the fields and phases of its events, the
metadata first, the `ts` order and the nesting on each thread. It does not check the names, the thread
numbers or the times.

### Redaction

Every file is redacted as a prompt is, by the writer's `redactor` (null: the game's own,
`GubbinsRedactor.for_this_game()`, made once): absolute paths, the user's and the machine's names,
email and IP addresses and token-like strings are taken out (see [guide.md](guide.md#the-redactor)).
The names of the scopes and of the GPU passes are the only texts a game puts in an export (with a
hitch's scene path, a `res://` path). Each name is redacted once as a text of its own when the names are
taken for the export, so every format, the summary and the CSV's `Scope:` headings write it redacted.
The finished text of the JSON and of the trace is then redacted too. The CSV holds only numbers and
those names.
Screenshots and save data are never written.

## The proofs

- The intern table, its overflow and its lookup with no lock once full, the threads' places (a
  refused thread asking again once a place is given back), nesting, a mismatched end on the main
  thread and the end of a scope begun before the recording on another, a full ring, the drain into a
  frame's totals on fed times, the figures' windows, the capture's full stop, the CSV's columns, and
  the trace's events, their order and their fields (`tests/native/test_scope_names.cpp`,
  `test_thread_places.cpp`, `test_thread_scopes.cpp`, `test_scope_totals.cpp`,
  `test_capture_record.cpp`, `test_capture_export.cpp`); the hitch detection on fed frames (the
  warm-up, the factor and the floor, the median of the frames before, on a window the frame would
  tip), and the hitch log's pre-roll and post-roll bounds, runs as one hitch, recovery, the slots'
  replacement and their spare records, the top scopes and the counters that changed
  (`test_hitch_detector.cpp`, `test_hitch_log.cpp`).
- The notes on fed calls: a result compared by its name and object, or by its ordinal; the two frames'
  tables and their room; the shares over the window; the scaling's slope and when it is unknown; and
  each span's own object, elements and result (`test_scope_notes.cpp`).
- The trace check's own tests (`tools/tests/test_trace_check.py`); CI runs the check on the trace the
  sample project's checks write.
- The checks (`project/tests/check_capture.gd`): the bindings and settings, the native helper's
  hashes on the running engine, scopes on the main thread and on a worker thread reaching a capture
  with their threads, nesting, the faults, the capture's full stops and what it lets go of, the note
  calls with nothing holding the recording changing no name and no fault, a rule on a scope figure
  turning the recording on and raising, the note figures of objects freed, hidden, out of the tree,
  in view and out of it, a frame's notes past their room, and the three files written, parsed back
  and redacted (a scope's name that is an absolute path among them); the hitch recorder held only while a
  panel or overlay is open and its setting is on; a planted spike (one frame of 150 ms or more
  inside a named scope, after the warm-up, headless) caught with its scope as the top scope, its
  scene, its pre-roll and post-roll (one cut short only where the next hitch's first frame is its
  last), marked on the panel's graph with a tooltip naming it, and
  exported (CI runs the trace check on its trace too); and, run with Capture switched off, that
  nothing records, holds or writes.

## Its cost

What Capture costs a game is **not yet measured** for this version. Off, or on and not held, a scope
costs its call and then one branch: the call is the engine's (a bound static method called from
GDScript or C#, or, from native code outside godotGubbins, the two calls into the engine the helper
makes). While recording, a scope reads the engine's clock twice and writes one span into its
thread's ring, and one that ends with a result takes its hash; it takes a lock or allocates only as
the recording section above says (a thread's first scope, a name's first begin). The main thread
drains the rings once a frame. A capture reads its counters once a frame and allocates nothing after
it starts. The hitch recorder, while a panel or overlay is open, records the scopes as a capture
does, reads the counters and judges each frame against the medians (two histogram reads); its
recording of a frame allocates nothing after its first hold, a hitch's copy of the pre-roll included
(a slot whose hitch your code holds takes the spare made for it). A hitch recorded costs a deferred
call, which makes the `GubbinsHitch` it hands out and a spare record for each of the next two slots
to open whose hitch your code holds (at most two records kept, however many hitches your code
holds); `get_hitches()` makes one `GubbinsHitch` for each hitch kept, and the same spares. An export
runs on a worker thread.