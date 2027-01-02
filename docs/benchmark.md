# Benchmark: limits, baselines and the report of a change

Benchmark measures one piece of your game the same way each time. You say what runs, for how many
frames, and the most that a figure may be. A script runs it, tells you what passed, and ends with an
exit code that a build server can read. Save a run as a baseline, and a later run tells you what your
change gained or cost, and whether that is beyond the noise. Stability: **experimental** (its API may
change before 1.0).

With the Project Setting `gubbins/modules/benchmark/enabled` off, no run starts.

| Question | Section |
|---|---|
| What do I put in a benchmark? | [Write a benchmark](#write-a-benchmark) |
| How do I run it, and what are its options and exit codes? | [Run it](#run-it) |
| How do I keep a run to compare with later? | [Baselines](#baselines) |
| How do I read the comparison? | [The report of a change](#the-report-of-a-change) |
| How do I use it from my own script? | [From a script](#from-a-script) |
| What is in the file? | [The JSON](#the-json) |
| What does it cost the frames? | [Its cost](#its-cost) |

## Write a benchmark

A benchmark is a `GubbinsBenchmark` resource. Make one in the editor and save it as a text resource.

| Property | What it is |
|---|---|
| `id` | Its name, which can name a file. |
| `version` | From 1. Raise it when you change the work. Runs of two versions are not compared. |
| `scene` | The scene to load, or nothing. |
| `starter` | A script that starts the work: see below. |
| `warm_up`, `frames` | The frames to leave out (120, and always 1 or more), then the frames to measure (600 by default, 100,000 at most). |
| `conditions` | The ways to run it, each a `GubbinsBenchmarkCondition`. With none, there is one, `default`. |
| `limits` | The most that a figure may be, each a `GubbinsBenchmarkLimit`. |
| `figures` | Further figures to read each frame, by their ids (`GubbinsFigures.get_ids()`). By default `draw_calls`, `primitives`, `objects`, `nodes`, `static_memory` and `video_memory`. |
| `random_seed` | The seed of the engine's random numbers (1), set before the scene loads. |
| `fixed_fps` | Above 0, each frame moves the game by the same step, so every run plays the same frames. |
| `max_fps` | The frame cap of its runs (0, the default, for none). The vertical sync is off. The suite sets both again after your starter returns. |
| `renderer_passes` | Measures the renderer's own GPU passes and the GPU's frame. The engine then profiles the GPU, which has a cost of its own. |
| `time_limit_s` | The most seconds one run may take, its start included (180). The run ends itself then. One that still runs 20 s later is ended by force. |

The **starter** puts the game in the state you want to measure:

```gdscript
extends RefCounted

func start(tree: SceneTree, run: GubbinsBenchmarkRun, options: Dictionary) -> Dictionary:
	var level: Node = tree.current_scene
	level.set_quality(options["quality"])
	await level.ready_to_play
	return {"quality": options["quality"]}
```

It may await. The run starts when it returns. The dictionary it returns, which may be empty, is written
in the report, and is compared with the one of a baseline. A starter that returns no dictionary, or that
a script error stops, ends the script with exit code 3. A starter that extends `Node` is added to the tree. To measure
something of your own, call `run.add_sample("name", value, "ms")` on the main thread: the figure is
`host.name`. Its unit is `ms`, `bytes`, `percent` or `count`. Samples given in the warm-up are left out.
Where a higher value is better, as with a score, call `run.add_sample("score", value, "count", false)`.

A **condition** has an `id`, the `options` that your starter gets (the suite never reads them), and
the `engine_arguments` of its runs, such as `--rendering-method` and `mobile`. Use conditions to
compare levels, or to switch off one system at a time.

A **limit** has a `figure`, a `statistic` of the run's frames (the mean, the median, which is the default,
the 95th or 99th percentile, the worst, or the 1 % or 0.1 % low: write the number, or `"mean"`, `"median"`, `"p95"`, `"p99"`,
`"worst"`, `"low_1"` or `"low_01"`), a `maximum` in the figure's own unit, and
the `conditions` it holds for (all of them when empty).

| Figure | What it is |
|---|---|
| `frame`, `work`, `physics`, `process`, `draw` | The frame and its parts, in milliseconds. `work` leaves out the wait. |
| `scope.<name>`, `scope.<name>.calls` | A cost scope's time and calls a frame, on every thread (see [capture.md](capture.md)). |
| `gpu_pass.<path>` | The GPU time of a pass that your game marks (see [gpu_passes.md](gpu_passes.md)). |
| `gpu_renderer_pass.<path>`, `gpu_frame` | The renderer's own passes and the GPU's frame. They need `renderer_passes`. |
| `hitches` | The hitches in the run. It needs a warm-up of 120 frames or more. |
| `draw_calls`, `nodes`, `video_memory`... | The benchmark's `figures`. `GubbinsFigures.get_ids()` gives every name. |
| `host.<name>` | Your own samples. |

A scope or a pass that did not run in a frame has 0 for that frame. One that did not run at all in a run,
but did in another run of the report, has 0 for that run.

## Run it

```
godot --headless --path <project> --script res://addons/gubbins/benchmark/run.gd -- --benchmark=res://benchmarks/harbour.tres
```

Each run is a process of its own. The conditions take turns, so that a drift of the machine's load
falls on each of them. Close other programs, and do not use the machine while it runs.

| Argument | What it does |
|---|---|
| `--runs=<count>` | The runs of each condition: 9 by default, 30 at most. Fewer than 6 give no verdict for a limit or for `--base`. Without it, `--base` does as many more as the count of the figures needs. |
| `--conditions=<id>,<id>` | Runs only these conditions, and judges only their limits. |
| `--windowed-runs` | Gives each run a window although the script has none. On Windows it opens on a desktop that no screen shows, and takes neither the keyboard nor the mouse. |
| `--show-windows` | Gives each run a window that you see. |
| `--commit=<text>` | Writes the version of your game in the report. |
| `--report=<file>` | Where to write the JSON (`user://gubbins/benchmark/<id>.json` by default). |
| `--markdown=<file>` | Writes the tables to a file too. |
| `--save-baseline=<name>` | Saves the report as a baseline. |
| `--baseline=<name>` | Compares the report with a baseline. |
| `--allow=<key>,<key>` | Compares although these conditions differ, such as `settings.window_width`. |
| `--base=<id>` | Compares each other condition with this one. |
| `--figures=<id>,<id>` | Compares only these figures. |
| `--gate` | Fails when a compared figure is worse, and gives no pass when one has no result. |

**The GPU needs a window.** A headless run gives the processor's figures only. For GPU figures, add
`--windowed-runs`, or leave `--headless` out.

**A pause is not the time of a frame.** With no window that can draw, Godot holds each frame to 6.9 ms. A run
that something held back gives no value for `frame` and `fps` (`paced`): this pause, a minimised window, or a
frame cap that your game sets while it is measured. Its report and its comparisons then show `work` in place of
`frame`. A headless benchmark with `fixed_fps` has no such pause. The vertical sync waits inside the draw. So where
your game turns it on, or the graphics driver forces it, `work` and `draw` have no value either, and `process`
stands for the frame.

**An error in your game takes the verdict.** The report lists the errors and warnings of the runs, each with its
place and its first measured frame. When an error stops a script, or a shader does not compile, a part of the
work did not run. That condition then has no result (`work_failed`), the round is the last, and no baseline is
saved. A run keeps 32 different errors of this kind and 32 other messages, and counts the rest.
A comparison names the messages that are new and those that went.

**A headless run needs no headset.** The suite starts each headless run with `--xr-mode off`, unless the
`engine_arguments` of a condition say otherwise. If your project has `xr/openxr/enabled` on, start the script
itself with `--xr-mode off` too, before `--path`. If no headset is connected, Godot otherwise shows a message
box and waits.

| Exit code | When |
|---|---|
| 0 | Every limit passed, or there is none. |
| 1 | A limit failed, or with `--gate` a figure is worse. |
| 2 | No certain result. |
| 3 | The benchmark could not run. The reason is printed. When a run failed, the script names the log that has its errors. |

**A result that is not certain is never a pass.** The suite takes the statistic of each run, then the
95 % interval of those values. A limit passes when the whole interval is at or below the maximum, and
fails when the whole interval is above it. Otherwise it has no result, and says why:

| Reason | What to do |
|---|---|
| `interval_spans_limit` | The runs lie on both sides of the limit. Do more runs, or make them steadier. |
| `too_few_runs` | Do 6 runs or more. When you compare many figures, do more, or name fewer with `--figures`. |
| `not_measured` | No run has the figure. Check its name, and that the code with the scope runs. |
| `frames_missing`, `samples_unknown` | A run ended early, or the figure was not known in some frames. |
| `headset_unused` | A headset's session ran, and nobody used the headset for a minute. A frame drawn meanwhile is not measured. |
| `unknown_figure` | No figure has this name. Correct it in the benchmark's `figures`. |
| `warm_up_too_short` | Use a warm-up of 120 frames or more, to judge hitches. |
| `spans_dropped` | Scopes ran too often in one frame, and some were not recorded. Put fewer scopes in loops. |
| `timestamps_lost` | The game reads data back from the GPU in every frame, which drops the timestamps. |
| `work_failed` | An error stopped a part of the work. Correct it: the report names it. |
| `paced` | Something held the frames back. Put the limit on `work`, or on `process` where `work` was held too. Or set `fixed_fps`. |
| `runs_differ` | The runs of one condition had different settings, such as another window size. |
| `module_off`, `no_rendering_device`, `no_renderer_marks` | Turn on what measures the figure. |

A comparison can also have no result because the conditions of the baseline differ (`conditions_differ`),
because the baseline has no run of the condition (`no_condition`), or because two conditions did not run in
the same rounds (`rounds_differ`).

## Baselines

`--save-baseline=<name>` writes `<name>.json` in the folder of the Project Setting
`gubbins/benchmark/baselines` (`res://benchmarks/baselines` by default). It holds the statistics of
each run and leaves the samples out, so it is small enough to keep under version control.

A baseline is good only for the machine and settings it was taken on. Before it compares a figure, the
suite compares the engine, the renderer, the hardware, the driver, the window, the quality settings,
the options, the engine arguments and the benchmark's version. Each difference is named, and gives no result unless
`--allow` names it. The file holds the hardware by class, and a short code that tells two graphics
cards, drivers or processors apart without naming them. The suite redacts the texts that the runs ran under, such as your options, and what
you give to `--commit`. The names that you chose for conditions, figures and settings stay as you wrote
them, because two reports are compared by them.

A baseline of an earlier version of godotGubbins that measured in another way is refused. Save it again.

A prompt that the suite makes for a coding agent names the baselines of the finding's scene, or says
how to save one (see [guide.md](guide.md)).

## The report of a change

```
godot --headless --path <project> --script res://addons/gubbins/benchmark/run.gd -- --benchmark=res://benchmarks/harbour.tres --baseline=before
```

It prints a table that you can paste in a commit or an issue, and writes the whole comparison beside
the report as JSON. This table shows the form, not a measurement:

| Figure | Before | After | Change | Verdict |
|---|---:|---:|---:|---|
| `frame` median | 8.120 ms | 7.310 ms | -0.810 ms (-10.0 %) | Faster |
| `scope.crowd` median | 2.040 ms | 1.220 ms | -0.820 ms (-40.2 %) | Faster |

The frame is compared by its mean, median, 95th and 99th percentiles, and 1 % and 0.1 % lows (the mean
of its slowest frames). Each other figure is compared by its median. The table always shows the
time of your scopes. It leaves out the other figures with no change to tell, and counts them. A change of less than 0.1 % is
never told as faster or slower, and `--gate` lets it pass: the table says "No change that matters" where it is certain.

- **Against a baseline** the runs are two separate sets. The change is the Hodges-Lehmann shift, tested
  by the exact rank-sum test. A drift of the machine between the two sessions is not in the interval.
  When you can, take the baseline just before the change is measured.
- **Between conditions** (`--base`) the runs of one round are a pair, so the machine's drift cancels.
  The test is the exact signed-rank test.
- **Many figures** would show a false change now and then. The suite corrects for their count (Holm),
  so all the figures of an unchanged game together show one in at most 5 % of reports. The interval of
  each figure is for that figure alone, so it can leave out 0 where the verdict is "no significant change".

## From a script

```gdscript
var benchmark: GubbinsBenchmark = load("res://benchmarks/harbour.tres")
var run := GubbinsBenchmarkRun.new()
run.record(benchmark, "high")
var measured: Dictionary = await run.finished
var report: GubbinsBenchmarkReport = GubbinsBenchmarkReport.make(benchmark)
report.add_run(measured, 1)
report.save("user://harbour.json")
```

This measures the running game as it is. It loads no scene and calls no starter. One run has no
interval, so its limits have no result. Call `run.listen()` before you load the work, so that the run also has
the errors of the load.

`GubbinsBenchmarkReport` also has `load`, `save_baseline`, `load_baseline`, `get_baselines`,
`get_limits`, `get_messages(condition)`, `has_failed_work(condition)`, `get_verdict`, `get_exit_code` and `to_markdown`. `make(benchmark, conditions)` judges only
the limits of those conditions. `GubbinsBenchmarkComparison` has
`with_baseline(baseline, report, allowed, figures)`, `of_conditions(report, base, figures)`,
`get_rounds_needed()`, `get_comparisons()`, `has_worse()`, `has_higher()`, `get_exit_code()`, `save(path)` and
`to_markdown(all)`, which with `true` also shows the figures that did not change.

## The JSON

| Field of the report | What it is |
|---|---|
| `format`, `version` | `gubbins_benchmark`, and the version of the form. |
| `name`, `commit` | The baseline's name, and what `--commit` gave (the first 12 digits of a whole hash). |
| `benchmark`, `resource` | What two reports must share, and the benchmark's path. |
| `asked` | The limits, one for each condition. |
| `where` | For each condition: `options`, `engine_arguments`, `environment`, `machine`, `settings`, `host_settings`, and `runs_differ`. |
| `runs` | Each run: `condition`, `round`, `frames_measured`, `gpu_frames_missed`, `unmeasured`, `messages` and `figures`. |
| `limits` | The limits judged: `verdict`, `reason`, `reason_text`, `estimate`, `low` and `high`. |
| `verdict`, `exit_code` | `pass`, `fail` or `no_result`, and the exit code of the limits. |

Each figure of a run has its `unit`, `higher_is_worse`, its `reason` (null when it is known), its `statistics` (`mean`,
`median`, `p95`, `p99`, `worst`, `low_1`, `low_01`) and its `samples`, to a ten-thousandth.

## Its cost

While it records, a run holds the frame sampler, the cost scopes, the GPU timestamps and what the benchmark's
`figures` need. In an empty headless scene that is about 0.002 ms a frame, measured on one desktop computer. The
scopes and the GPU passes of your game add to it. Each error or warning adds about 0.002 ms while a run listens. A
run is compared with runs that have the same cost. While nothing records, it holds nothing.
