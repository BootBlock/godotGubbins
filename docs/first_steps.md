# First steps: from a slow game to a proved gain

Follow these steps in order. [The README](../README.md#quick-start) says how to put the panel and the findings view into your
game first.

## 1. See what limits the frame rate

With Diagnose on, Redline's Overview shows a "Bound by" verdict, judged over 2.5 seconds so it holds
still long enough to read: held by the frame cap or VSync, the GPU, CPU rendering, game logic,
physics, memory or video memory, waiting on something outside the game, or a cause of your own (a
host figure spent inside a part of the frame, such as "Streaming: 6.0 of 20.0 ms").

## 2. Let the rules find the problem

Each rule is a text resource with a trigger in a small language over the game's figures, such as
`nodes_processing > budget.nodes_processing for 3s`. Triggers are compiled once and evaluated once a
second. The core pack covers:

- a script-heavy frame;
- too many nodes processing every frame;
- pipelines that compile the first time something is drawn, and the hitches they cause;
- too many draw calls;
- shadow cost;
- overdraw;
- global illumination and volumetrics on weak hardware;
- physics jitter without physics interpolation;
- physics cost;
- leaks (orphan nodes, objects and resources that keep growing), and lists that only grow;
- a log that never stops: messages written many times a second in normal play;
- log functions that run while their switch is off: a `_process` that only prints still costs its call.

A finding that costs frame time states how much it costs against your budget. The findings view lists
the standing findings first, with the costliest at the top.

## 3. Read what to do about it

Select a finding to see what it means, its likely causes, what to check first, the fixes with their
trade-offs, links to Godot's own documentation, and how the fix is verified. After a fix, the
finding resolves, and it is marked **verified** once the guidance's verify clause has held for its
window.

![A finding's guidance in the findings view](images/theme-findings.png)

## 4. Catch hitches as they happen

While Redline is open and Capture is on, the hitch recorder keeps the frames before and after each spike, with their
cost scopes, counters, pipeline compiles and scene, and marks the spike on Redline's graphs. The
tooltip over a mark shows the frame time against the median, the largest part of the frame and the
costliest scope. The recorder starts to judge after 120 frames.

## 5. Time your own code

Wrap a system in a cost scope (`GubbinsScope.begin(&"ai")` and `end()`, from GDScript, C# or C++;
other GDExtensions can use a header-only helper). While nothing is recording, a scope costs one
branch beyond the engine's call into it. A layout, a pin or
a rule reads its time a frame as `scope.<name>`, and its calls a frame as `scope.<name>.calls`.

## 6. See which GPU pass is slow

The GPU tab lists the passes that take the most GPU time, each with its mean, its 95th percentile and
its share. Mark a pass of your own with two timestamps, and it appears beside the renderer's, which the
engine marks only while it profiles the GPU. A rule can read a pass as `gpu_pass.<path>`. The times
have not yet been compared with the engine's own table on a real GPU.

## 7. Ask which rewrite the hot path needs

While the findings view is shown, the advisor measures the cost scopes behind a processor or physics
finding and reads the GDScript that they time. It puts the cheapest changes first: do less work, then
fix the script. Only then does it weigh C++, worker threads, and a compute, vertex or fragment shader.
It says how sure it is and why it did not choose the others. It states no gain that is not measured,
and none is measured yet.

## 8. Prove the gain

Write a `GubbinsBenchmark` resource that says what runs, for how many frames, and the most that a figure
may be. Save a baseline, make the change, and compare:

```
godot --headless --path <project> --script res://addons/gubbins/benchmark/run.gd -- --benchmark=<file> --save-baseline=before
godot --headless --path <project> --script res://addons/gubbins/benchmark/run.gd -- --benchmark=<file> --baseline=before
```

The report is a Markdown table and JSON. A result that is not certain is never a pass. A headless run
gives the processor's figures only; GPU figures need a window.

## 9. Open it in other tools

Export a capture or a hitch as CSV with PresentMon-style columns, as JSON, or as a Chrome trace that
opens in [Perfetto](https://ui.perfetto.dev/): the frames and their parts on one track, and each
thread's scope spans and the counters beside them. With `gubbins/capture/gpu_passes` on, the GPU passes
have tracks of their own.
