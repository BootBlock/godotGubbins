# Capture: record the game frame by frame

Capture times your own code and records the running game for later study. [**Cost scopes**](scopes.md) put a
native timer around a block of a game's code, from GDScript, C# or C++; their time and calls a frame
are figures a Redline board shows and a Diagnose rule reads. A **capture** records the game frame by
frame (each frame's parts, the counters a board reads, and every scope span on every thread) into
storage sized once, and the **capture writer** exports it as CSV (PresentMon-style columns), JSON
and a Chrome trace that opens in Perfetto and chrome://tracing. The [**hitch recorder**](hitches.md)
keeps the frames around a hitch.
Stability: **experimental** (its API may change before 1.0).

With the Project Setting `gubbins/modules/capture/enabled` off (or `GUBBINS_MODULE_CAPTURE=OFF` at
build time) it does nothing at all: no scope records, no capture starts, no file is written, and no
scope figure resolves (a layout or a rule that names one leaves it out quietly,
`GubbinsFigures.get_missing_module`), and no board holds the hitch recorder. On, it still does
nothing until something holds the recording: past its call (the engine's call of a bound static
method from GDScript or C#), a scope then costs one branch.

| Question | Section |
|---|---|
| How do I record? | [The capture](#the-capture) |
| What is in the files, and what is removed from them? | [The export](#the-export) |
| What does it cost the game? | [Its cost](#its-cost) |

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

The script `addons/gubbins/tools/record_scene.gd` does this for a scene from the command line, and prints the times of its parts and
scopes and its longest frames.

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
email and IP addresses and token-like strings are taken out (see [guide.md](redactor.md#what-it-hides)).
The names of the scopes and of the GPU passes are the only texts a game puts in an export (with a
hitch's scene path, a `res://` path). Each name is redacted once as a text of its own when the names are
taken for the export, so every format, the summary and the CSV's `Scope:` headings write it redacted.
The finished text of the JSON and of the trace is then redacted too. The CSV holds only numbers and
those names.
Screenshots and save data are never written.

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