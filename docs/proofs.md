# What the tests prove

This page is for somebody who wants to check the suite itself. For each module it says what the tests prove, and in which file.
You do not need it to use the suite.

- [Advisor](#advisor)
- [Benchmark](#benchmark)
- [Capture](#capture)
- [Counters](#counters)
- [Diagnose](#diagnose)
- [GPU passes](#gpu-passes)
- [Guide](#guide)
- [XR](#xr)

## Advisor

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

## Benchmark

- The statistics against published tables, the p values, the correction for many figures (200 sets of
  20 unchanged figures), ties, a wild run, too few runs, the verdict of a limit and of a
  change (`test_benchmark_statistics.cpp`, `test_benchmark_judgement.cpp`).
- Which frames a run leaves out for an unused headset, and when it gives up
  (`test_benchmark_frame_gate.cpp`).
- When the time of a frame is a pause, and which messages a run keeps (`test_benchmark_pace_watch.cpp`,
  `test_benchmark_messages.cpp`).
- The checks (`project/tests/check_benchmark.gd`): a short run, its scopes and its reasons; the limits;
  a baseline saved, loaded and refused under other settings; the switched-off module.
- The script as you start it (`project/tests/check_benchmark_script.gd`): its exit codes, its files,
  and a condition that works 3 ms a frame, which fails the gate against one that works 0.2 ms.
- Runs in a window (`tools/benchmark_window_check.py`, not in CI): nobody sees it, held
  frames are `paced`, no process stays.
- Not proven: a driver that forces the vertical sync.

## Capture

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

## Counters

- The readings and their reasons through the worker's handover, the reads' schedule (a read at each
  sample of a board that samples once a second), the holds counted per counter, the rates' first
  reading dropped, the processor shares (zero time, a counter run backwards, the logical processors,
  the clamp), Windows' GPU Engine instances (parsed, summed per engine, the busiest taken, another
  adapter's ignored; a load read after a failed read is the new read's; the instances' buffer grown
  only to the size PDH gives when asked with no buffer), the engine's adapter chosen only where it
  alone has the engine's name, and the texts of Linux's files: a process's name with spaces and `)`,
  a missing `smaps_rollup` field, a text a full buffer cut short, a DRM client open through two
  files, the vendors' names, the graphics device chosen only where it alone is of the engine's
  vendor (`tests/native/test_counter_reading.cpp`, `test_worker_reading.cpp`, `test_cpu_share.cpp`,
  `test_gpu_engine_instances.cpp`, `test_proc_text.cpp`).
- The count of the heaps, on a Windows that has it: it moves by the blocks taken and freed, in the
  addon's C runtime and in the engine's, and never fails while other threads allocate
  (`test_heap_bytes.cpp`).
- The checks (`project/tests/check_counters.gd`), on Windows and on Linux in CI: the bindings and
  every counter listed; nothing read and no worker started while nothing is held; held through a
  panel, the process's processor use and memory read above 0 (a wait of 60 seconds at most), the
  machine's read or explained, and the adapter's counters headless each with its reason; the
  resident memory within a tenth of the operating system's own tool's (`tasklist` on Windows,
  `ps -o rss=` on Linux); the process's counters still read the moment their panel rebuilds; no read
  once the last holder lets go; a process's processor time read, and an unreadable one explained; no
  reason that names the
  adapter or a system path; and, run with Counters switched off (CI's counters-off run), that
  nothing is read, no worker starts and every counter says why.
- Not yet proven: the processor, GPU and video memory figures against the operating system's own
  tools (Task Manager or `typeperf` on Windows, `top` and `radeontop` on Linux) on a real GPU, which
  needs a windowed run on that hardware.

## Diagnose

Every rule is proven on **fed figures** (`project/tests/check_core_rules.gd`, in CI): figures that
model its cause raise it exactly when its sustain window has held, with the cost its table gives;
the clean figures keep it quiet; a single window's spike does not raise it; and it resolves once its
cause goes. Each also has a **real scene** (`project/diagnose/`, listed in `proofs.gd`) that causes
it, a modest cause, and a clean scene that causes none. Every scene, headless or windowed, runs for
the same **proof horizon** (`proofs.gd`, `HORIZON_WINDOWS`, 28 diagnose windows): past the last window at
which any core rule but `MEM-GROWTH-001` can first be raised (the leak rule's, window 25), so a scene that must fire its
rule and nothing else, or the clean scene that must fire nothing, is watched long enough for every
rule to show a false fire. `MEM-GROWTH-001` needs 90 windows, so its scene and the windowed clean scene run for 93. A scene whose rule reads a count or a rate is sized from the rule's
threshold, one whose rule reads a time or the GPU is a chosen cause. Five of the scene proofs run
now, headless, in CI; the other eight are written but **not yet run**: they need a window and a
real GPU, and run in the deferred measurement block.

- The rules that read only counts and settings (`CPU-NODES-001`, `PHYS-JITTER-001`,
  `MEM-LEAK-001`, `CPU-LOG-001`, `CPU-LOG-002`) run on their scenes headless in CI (`project/tests/check_diagnose_scenes.gd`):
  each scene, and the clean scene, runs for the proof horizon under a diagnosis of these five rules
  alone, and must fire its rule and no other of the five; the clean scene none.
- The scene of `MEM-GROWTH-001` also runs headless in CI, against the memory that the engine counts, with a second of the
  diagnosis for each step, so it takes no minute and a half: a list that only grows fires it, and one that stops does not.
- The rules that read times or the GPU run windowed, on a real GPU, one process at a time, as part
  of a release's measurement block (never on a shared runner):

  ```
  godot --path project --script res://diagnose/run_proofs.gd [-- --only=<scene>]
  ```

  It runs each scene, and the clean scene, for the proof horizon under a live diagnosis of the core
  pack, with the host's budgets the proof budgets (`project/diagnose/proof_budgets.tres`: the
  shipped budgets with the GPU's and each part's time budget halved or lower, and the frame budget
  kept at 16.67 ms, which "Bound by" judges against), prints the rules each scene fired, then checks on the
  shadows scene that each render pass figure reads its own pass (headless every pass reads 0). It
  exits 0 when every scene fired its rules and nothing else, the clean scene fired none and every
  pass figure read its pass; 1 on a miss, a false fire, a figure read from another pass, or a core
  rule that did not load. With `--only`, it runs that one scene and leaves out the check of the render
  passes.

## GPU passes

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

## Guide

- The redactor's corpus (`tests/native/test_redactor.cpp`): paths of Windows, Linux, macOS and
  Android, names in node paths and in error messages, emails, addresses and tokens, assembled at run
  time from synthetic parts (so no file of the repository holds text the personal-data scan refuses):
  nothing personal survives, and every project path comes back as `res://`.
- The template, the fill, the cut and the token estimate (`tests/native/test_prompt.cpp`), and the
  verify clause in the rules engine (`tests/native/test_rule_engine.cpp`).
- The checks (`project/tests/check_guide.gd`): the bindings and settings, every core rule's guidance
  resolving whole and its verify clause compiling, verified findings end to end on scripted figures
  (every core rule's fix verified once its cause goes), the packs, the faults, the prompt's cap and
  cut, the template's faults and the evidence bundle; and, run with Guide switched off, that nothing
  of it does any work.
- The findings view and the preview (`project/tests/check_findings_view.gd`), driven through their
  own controls' signals on a scripted diagnosis: the rows follow each raise, resolve, verify and
  change of cost in their order, the pool's rows are reused, a hidden view (and, run with Guide
  off, any view) does no work and holds nothing, the guidance shown is the selected finding's, the
  text copied is the text shown, the counts shown are the builder's, rewrite advice from a scripted
  source is shown in its order and its prompt built by its own builder, the preview switched off
  copies at once and says so, and an exported bundle is then named by the prompt.
- The broken sample scene (`project/tests/check_broken.gd`): run headless as the current scene under
  the project's own diagnosis for the proof horizon, it raises `CPU-NODES-001` and no other rule;
  the prompt built from its gathered evidence names the rule, the scene's `res://` path, the
  measured count of nodes processing and the verify clause. The scene's root is named after a
  synthetic user (assembled at run time and told to the game's own redactor as a user name), so the
  gathered node path carries a personal value into the builder: the prompt keeps the node path with
  the name taken out and counted, so a builder that stops redacting fails it.
- **Deferred: a prompt pasted into an agent leads to the fix** (a recorded manual check, not yet
  run). Its steps: (1) build the library and stage the sample project (see
  [building.md](building.md)); (2) open `project/` in Godot 4.8 and run the main scene; (3) wait
  until `CPU-NODES-001` is listed in the findings view, select it and check its guidance; (4) press
  **Copy prompt for an agent**, export the evidence bundle in the preview, check the text and the
  redaction counts, and copy it; (5) in a fresh copy of the sample project, give the prompt and the
  bundle to a coding agent with nothing else, and let it change the project; (6) run the main scene
  again: the fix passes when `CPU-NODES-001` is not raised for the proof horizon (28 diagnose
  windows, 28 seconds at a steady frame rate) or, raised, resolves and is marked verified, and the
  coins still spin and bob; (7) record the agent, its model, the change it made, and the figures
  before and after.
- A golden prompt for each core rule (`project/tests/check_prompts.gd`, `project/tests/prompts/`): fed
  fixed evidence, the built prompt equals its committed file. Run the checks with
  `-- --update-golden` to write them afresh after a deliberate change, and review the diff.

## XR

- Written, with no headset: whether the library loads early, the refresh interval, late frames, the
  render thread's times, every figure with its reasons, and the foveation rules
  (`tests/native/test_xr_frames.cpp`, `tests/native/test_xr_headset.cpp`); the budget, the cap and the
  sampler's statistics with a scripted headset (`tests/native/test_headset_wiring.cpp`).
- Written, on the engine with no headset (`project/tests/check_xr.gd`): the library's load level with
  XR on and off, every figure's reason, and the project's own budget where there is no headset.
- Not yet proven: any figure on a real headset; the wrapper beside another that asks for the same
  extension; the foveation answers; the cost.
