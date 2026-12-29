# GPU passes: the GPU time of each pass

GPU passes measures how long the GPU takes for each pass of a frame: the passes your game marks, and
the renderer's own (shadows, opaque, transparent and the rest). A script starts a run of a fixed
number of frames and gets every sample back, with the median, the 95th and 99th percentiles and the
worst, as a dictionary or as JSON. A time that is not known is never shown as 0: the result says why.
Stability: **experimental** (its API may change before 1.0).

With the Project Setting `gubbins/modules/gpu_passes/enabled` off (or
`GUBBINS_MODULE_GPU_PASSES=OFF` at build time) it does nothing at all: a run finishes with no frames
and says that the module is off.

## Measure a run

```gdscript
var run: GubbinsGpuPassRun = GubbinsGpuPasses.record(600, 120)
run.conditions = {"scene": "harbour", "level": "high"}
var result: GubbinsGpuPassResult = await run.finished
FileAccess.open("user://gpu_passes.json", FileAccess.WRITE).store_string(result.to_json())
```

`record(frames, warm_up)` leaves the first `warm_up` frames out (120 by default), then keeps `frames`
frames (600 by default). It always emits `finished(result)`, on a later frame, also where nothing can
be measured. You can await it without another reference to the run. `stop()` ends a run early:
`finished` still comes after the call, and the result holds the frames measured so far. A run has
1 to 100,000 frames: for any other number, `record` gives null and an error. `is_recording()`,
`get_frame_count()` and `get_result()` (null until the run ends) say how a run goes, and
`GubbinsGpuPasses.is_reading()` says whether anything reads the timestamps now.

Start the game with `--gpu-profile` to measure the renderer's own passes too (see "The renderer's
passes" below).

## Mark your own passes

Write a timestamp before and after the pass, on the render thread, with the same label:

```gdscript
var device := RenderingServer.get_rendering_device()
device.capture_timestamp("water/blur|begin")
# ... the pass's compute or draw list ...
device.capture_timestamp("water/blur|end")
```

- A label may have levels, parted by `/` or `|`. A level above passes has a time of its own: the time
  its passes cover, in which time that two of them share counts once.
- The Project Settings `gubbins/gpu_passes/begin_suffix`, `gubbins/gpu_passes/end_suffix` and
  `gubbins/gpu_passes/separators` change the
  form. `gubbins/gpu_passes/prefix` is left out of each label that starts with it (empty by default).
- The engine does not take a timestamp inside a draw or compute list that has drawn or dispatched.
- A frame has room for `debug/settings/profiler/max_timestamp_query_elements` timestamps (256 by
  default), the renderer's among them. The result gives the most that a frame held, and the limit.
  While anything reads the timestamps (a run, a figure or a capture), the suite writes one more, or
  two in a frame drawn while a headset is not in use.
  The result does not count them.

## The renderer's passes

The engine marks its own passes only while it profiles the GPU:

- Start the game with `--gpu-profile`. The engine then also prints its own table once a second.
- Or run the game with a debugger (from the editor, for example). A run, a figure or a capture then turns the
  engine's visual profiler on, and the last of them to end turns it off again.

Without these marks your own passes are still measured. The renderer's passes, the frame's time and
each share of the frame are not known, and the result gives the reason `no_renderer_marks`.

A pass of the renderer's lasts from its mark to the next one, so its time includes the passes of yours
that run inside it. `own_samples_ms` gives its time without them. A name with "(Parallel)" is of
passes that the renderer runs at the same time: it has one time, which cannot be split.

## The result

`GubbinsGpuPassResult` answers `is_available()`, `get_reason_code()`, `get_reason()`,
`has_renderer_passes()`, `get_frame_count()`, `get_missed_frames()`, `get_passes()`,
`to_dictionary()` and `to_json()`. The JSON has these fields:

| Field | What it is |
|---|---|
| `format`, `version` | `gubbins_gpu_passes`, and the version of the form. |
| `available`, `reason`, `reason_text` | Whether it holds a frame, and why not. |
| `environment` | The engine, the renderer, the platform, and the hardware by class only. While a headset's session runs, also its runtime, model and refresh rate. |
| `settings` | The frame cap, the vertical sync, the window's size, the 3D scale and the anti-aliasing when the run ended, and the form of the labels. |
| `conditions` | What the host said of the run, as it was given. |
| `frames` | The frames `asked`, `warm_up`, `recorded` and `missed`, and `stopped_early`. |
| `marks` | The most timestamps in a frame, and the engine's limit. |
| `renderer_passes` | Whether the renderer's passes are known, and why not. |
| `frame` | The time from the frame's first timestamp to its last: statistics and samples. Null without the renderer's marks. |
| `passes` | Each pass: see below. |

| Field of a pass | What it is |
|---|---|
| `path`, `renderer` | Its levels, parted by `/`, and whether it is the renderer's own. |
| `known`, `unknown`, `absent` | In how many frames its time is known, is not known, and in how many it did not run. |
| `median_ms`, `p95_ms`, `p99_ms`, `worst_ms`, `mean_ms` | Of the known times only. Null without one. |
| `share` | Its part of the frames' GPU time, from 0 to 1. A frame in which it did not run counts as none. |
| `samples_ms`, `states` | A value and a letter for each frame: `k` known, `u` unknown, `a` absent. The value is null unless known. |
| `own_samples_ms` | Of a renderer's pass: its time outside every pair of timestamps. |

A pass's time, or the frame's, is not known where a begin has no end, an end has no begin, or the GPU's clock ran backwards.

The JSON names no graphics adapter, driver or machine. To compare runs of one machine, write what you
need in `conditions`.

| Reason | When |
|---|---|
| `module_off` | The module is switched off. |
| `no_rendering_device` | The game runs headless, or with the Compatibility renderer. |
| `no_frames` | The run ended before it measured a frame. |
| `no_renderer_marks` | A frame had no marks of the renderer's own passes. |
| `timestamps_lost` | Every frame lost its timestamps. |
| `headset_unused` | A headset's session ran, and nobody used the headset for a minute. |

## The passes as figures

While the game runs, each pass is a figure of the catalogue. A layout, a pin or a rule names it:

| Id | What it is |
|---|---|
| `gpu_pass.<path>` | The mean GPU time of the pass a frame, in milliseconds. |
| `gpu_pass.<path>.median`, `.p95`, `.p99`, `.worst` | The median, the 95th and 99th percentiles and the longest time. |
| `gpu_pass.<path>.share` | Its part of the frames' GPU time, in percent. It needs the renderer's own marks. |
| `gpu_renderer_pass.<path>`, with the same endings | The same figures of one of the renderer's own passes. |

`<path>` is the pass's levels, parted by `/`, as the result of a run names it
(`gpu_pass.water/blur.p95`). Each figure is of the last 1,200 frames, without those
drawn while a headset is not in use. A percentile is within 1 part in
128 of the exact one. A pass that did not run, or whose time is not known, shows `---`, and a rule
reads it as unknown. `GubbinsFigures.get_ids()` lists the passes met since a reader last started.

The renderer's names have spaces, so a rule's trigger writes the id in quotes:
`'gpu_renderer_pass.Render Shadows.p95' > 3`.

The marks are read only while an open panel or overlay, or a rule, holds one of these figures.

`gpu_passes` is a table of the 14 passes that take the most GPU time in total, with the mean, the 95th
percentile and the share of each. The mean is of the frames in which the pass runs, so a pass that runs
rarely may have a longer mean than a pass above it. The panel's GPU tab shows it. A level that only holds passes is not in the table. A pass that runs
inside another one counts in both. Hover a name that is cut short to read it whole.

## The passes in a capture

Set `gpu_passes` on a `GubbinsCapture` (or the Project Setting `gubbins/capture/gpu_passes`) to keep
each run of each pass. The Chrome trace then draws them on lines of their own (see
[capture.md](capture.md#chrome-trace-tracejson)).

## A device of your own

A local rendering device keeps its own timestamps, which the suite does not read. Give them to a run
yourself, one frame at a time:

```gdscript
var run := GubbinsGpuPassRun.new()
run.begin(100)
# For each frame: its number, and each timestamp's name and GPU time in nanoseconds, in order.
run.add_frame(number, names, gpu_nsec)
```

## How it reads

While a run records, a figure is read or a capture keeps the passes, the main thread asks the render thread for the timestamps once a frame drawn,
and takes them on a later frame. The engine gives a frame's timestamps two or three frames late. Each
frame counts once. A frame that loses its timestamps counts as missed: the engine drops them when the
game reads data back from the GPU in the middle of a frame (`get_image()` on a viewport's texture,
for example). A run ends early when 120 frames in a row lose them. While nothing reads them, nothing is
connected and the render thread is asked for nothing.

## The proofs

- The names, the pairs, the groups, the time that passes share, a missing begin or end and a clock
  that runs backwards; the run's warm-up, missed and repeated frames, states and shares; and the queue
  between the two threads (`tests/native/test_pass_table.cpp`, `test_pass_run.cpp`, `test_frame_queue.cpp`).
- The figures' window, its percentiles against the exact ones, and its shares (`test_pass_window.cpp`); the
  runs a capture keeps, and the lines a trace draws them on (`test_pass_table.cpp`,
  `test_capture_record.cpp`, `test_capture_export.cpp`).
- The checks (`project/tests/check_gpu_passes.gd`), headless on Windows and Linux in CI: a run that
  can measure nothing finishes and says why; frames given by hand come out as the right JSON; and
  with the module off nothing is measured. The figures resolve, and a capture that asks for the passes
  records without them.
- Not yet proven: a run on a real GPU, its passes against the engine's own `--gpu-profile` table. It
  needs a window.

## Its cost

What GPU passes costs a game is **not yet measured** for this version. While nothing reads the passes it does
nothing. While something does, each frame costs one call on the render thread, which copies the
timestamps, and the sums on the main thread.
