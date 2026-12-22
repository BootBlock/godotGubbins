# Changelog

All notable changes to godotGubbins are listed here. Versions follow Semantic Versioning; before
1.0, a minor release may change any API.

## Unreleased

- The build (CMake and Ninja over godot-cpp, Godot 4.8 API), CI for Windows x86_64 and Linux
  x86_64, the sample project, release packaging and the personal-data checks.
- The core: the sampler (each frame split into physics, process, draw and work, from the engine's
  own marks), reference-counted probes, fixed histories, rolling figures (mean, worst, percentiles
  and lows within one histogram bin), exact run statistics, the machine memory reader, the host seam
  (`GubbinsHost`, `GubbinsSource`, `GubbinsRowSpec`), module switches at build and run time, native
  unit tests, and the sample project's bench scene.
- Redline (experimental): `GubbinsPanelView`, a performance panel of tabs of figures and graphs, and
  `GubbinsOverlay`, a compact overlay of pinned figures, both drawn natively and doing no work while
  hidden. Layouts (`GubbinsLayout`), pins (`GubbinsPins`, saved per player), budgets
  (`GubbinsBudget`) and palettes (`GubbinsPalette`, three shipped) are resources; the figure
  catalogue (`GubbinsFigures`) lists every figure. Each board times itself, and the panel shows
  that cost. What Redline costs a game is not yet measured for this version
  ([docs/redline.md](docs/redline.md)).
- Diagnose (experimental): "Bound by" (`GubbinsBoundBy`, and the `bound_by` row on Redline's
  Overview while Diagnose runs), which judges over 2.5 seconds what holds the frame rate back and can
  name a host's own figure spent inside a part of the frame (`GubbinsRowSpec.frame_part`); the rules engine
  (`GubbinsDiagnosis`, `GubbinsRule`, `GubbinsFinding`, `GubbinsScriptedMetrics`) with its trigger
  language compiled once at load, sustain windows, ranking by cost, rule packs
  (`gubbins/rules/packs`) and overrides by id (`gubbins/rules/overrides`). The figure catalogue
  gains the engine's physics and frame-cap settings, budgets (`budget.<figure>`), the project's
  custom monitors and the figures a running module adds ("Bound by" and its causes; a layout that
  names a figure of a module that does not run leaves it out, `GubbinsFigures.get_missing_module`);
  the host gains `_frame_cap_name`. What Diagnose costs a game
  is not yet measured for this version ([docs/diagnose.md](docs/diagnose.md)).
- Diagnose's core rule pack (`addons/gubbins/rules/core/`): ten rules, for a script-heavy frame,
  too many nodes processing, first-sight pipeline compiles, too many draw calls, shadow cost,
  overdraw, global illumination and volumetrics on weak hardware, physics jitter without
  interpolation, physics cost and leaks, each proven on fed figures, with a scripted scene each in the
  sample project (`project/diagnose/`): three run headless in CI; the seven that read times or the
  GPU are run windowed by `run_proofs.gd`, not yet run. The figure catalogue gains the census of the
  scene tree (`GubbinsCensus`, held through `GubbinsProbes`: the nodes processing, the shadowed
  lights and the VoxelGI volumes, by a walk of the tree at 0.5 Hz), the main view's render passes
  (draw calls and primitives, visible and shadow) and its settings (SDFGI, volumetric fog, SSIL, its
  3D pixels, an integrated GPU); the shipped budgets gain `nodes_processing`.
- Guide (experimental): guidance for each rule (`GubbinsGuidance`, with `GubbinsGuidanceFix` and
  `GubbinsGuidanceLink`), read from guidance packs as rule packs are (`GubbinsGuidebook`, the core
  pack `addons/gubbins/guidance/core/` with a guidance for each core rule, project packs in
  `gubbins/guidance/packs`); verified fixes (a resolved finding's guidance verify clause, compiled
  with the rules and evaluated in the same pass, holding for its sustain window marks it verified:
  `finding_verified`, `GubbinsFinding.is_verified`, `GubbinsDiagnosis.get_verifying`); the prompt for
  an agent (`GubbinsPromptBuilder`, `GubbinsPrompt`, `GubbinsEvidence`, `GubbinsPromptTemplate` with
  the shipped `addons/gubbins/prompts/default.tres`), cut by priority to `gubbins/prompt/max_characters`
  and redacted; evidence bundles written on a worker thread (`GubbinsEvidenceWriter`); and the
  setting `gubbins/prompt/preview`. A golden prompt for each core rule. What Guide costs a game is
  not yet measured for this version ([docs/guide.md](docs/guide.md)).
- Guide's findings view (`GubbinsFindingsView`), a control built of standard controls that lists a
  diagnosis's findings (standing, resolved and verified, costliest first) with their guidance and
  "Copy prompt for an agent", updates only on the diagnosis's signals, reuses its rows and does
  nothing while hidden; the prompt preview (`GubbinsPromptPreview`), which shows the exact text, its
  size, token estimate, redactions and cut before anything reaches the clipboard (unless
  `gubbins/prompt/preview` is off) and exports the evidence bundle; `GubbinsDiagnosis` gains
  `costs_changed`. The sample project gains a broken scene with one fault (`project/broken/`) and a
  main scene that shows the panel and the findings view over it. What the view costs a game is not
  yet measured for this version.
- The core's redactor (`GubbinsRedactor`), which rewrites absolute paths to `res://` and `user://`
  and removes user and host names, email and IP addresses and token-like strings, with counts by
  kind; pack loading shared by rules and guidance. A finding keeps the "Bound by" verdict as it was
  raised (`GubbinsFinding.get_verdict`, `GubbinsScriptedMetrics.verdict`).
- The bench scene's options for Redline's conditions, tabs, captures, UI scale, fonts and palettes,
  and `tools/redline_ab.py`, the A/B that measures what Redline costs a game.
- Capture (experimental), its first half: cost scopes (`GubbinsScope.begin`, `end`, `get_faults`,
  `get_names`, `is_native_helper_bound`), nesting on any thread, recorded only while held and,
  past the engine's call into them, one branch otherwise, with the native helper `addons/gubbins/include/gubbins_scope.hpp` for other
  GDExtensions; the scope figures `scope.<name>` and `scope.<name>.calls`, which a board shows and a
  rule reads; captures (`GubbinsCapture`, sized by `gubbins/capture/max_frames` and
  `gubbins/capture/max_spans`, stopping themselves when full) of each frame's parts, the board's
  counters and every scope span; and their export on a worker thread (`GubbinsCaptureWriter`) as
  CSV with PresentMon-style columns, JSON and a Chrome trace, redacted; `tools/trace_check.py`
  checks a trace. The sampler gains native frame listeners and each frame's marks in time; the
  evidence writer's background writing and the hardware classes move into the core, its behaviour
  unchanged. What Capture costs a game is not yet measured for this version
  ([docs/capture.md](docs/capture.md)).
- Capture's hitch recorder (experimental): `GubbinsHitchRecorder`, held by Redline's panel and
  overlay while they are open (`gubbins/capture/hitches`, on by default) and doing nothing otherwise,
  judges each frame against the rolling median of the 120 before it (`gubbins/capture/hitch_factor`
  and `hitch_min_ms`), keeps each hitch (`GubbinsHitch`) with its pre-roll, run and post-roll
  (`hitch_pre_roll`, `hitch_post_roll`, `hitch_max_spans`), its peak frame's largest part and
  costliest scopes, the counters that changed over it and the current scene, keeps the last
  `hitch_keep` in storage made once, and emits `hitch_recorded`; `GubbinsCaptureWriter.write_hitch`
  exports one as a capture is. The figure `hitches` (on the full layout's Frames tab) counts the last
  minute's, and Redline's graphs mark each hitch, its tooltip naming its largest part and top scope.
  Every export now redacts each scope's name as a text of its own, so a path in one is taken out of
  the CSV's headings too. What the hitch recorder costs a game is not yet measured for this version.
- Counters (experimental): `GubbinsCounters` and the figures `counter.<id>` (the process's and the
  machine's processor use, the process's private and resident memory, the GPU's load and the video
  memory used, budgeted and in total), read once a second on a worker thread and only while held,
  each unavailable one with a fixed reason; the machine memory reader and it share one worker
  reading. On Windows from the kernel, PDH and DXGI (both loaded from the system folder at the first
  read that needs one); on Linux from `/proc` and the graphics device's `/sys` files (amdgpu's load
  and video memory) and the process's DRM clients. `GubbinsCounters.read_process` reads another
  process's processor time and I/O operations, and `private_bytes_now` the process's private bytes
  for an allocation check. The shipped full layout's Memory tab shows them under their own heading
  (`heading.counters`, left out with the module), and the sample project's still check now also
  fails a board whose private bytes grow. What Counters costs a game is not yet measured for this
  version ([docs/counters.md](docs/counters.md)).
- A default UI theme (`addons/gubbins/themes/ui_default.tres`) for the suite's own controls, worn
  only when the game gives none: compact, with Inter and JetBrains Mono (both SIL OFL 1.1),
  tabular figures, 1 px borders and status badges, and painted from the palette in force
  (`GubbinsUiTheme.paint`). The host picks it: `_suite_theme`, then `ui_theme`, then the game's
  own theme with `use_project_theme`, then the shipped one. A finding's row shows its severity and
  state as badges and a metadata line (rule, area, when it was raised, resolved and verified, its
  evidence count and verdict); its guidance lists the evidence captured when it was raised.
  - The theme follows a type scale of Inter weights and optical sizes, a 4 px spacing grid and
    surfaces told apart by tone (with edges on the high-contrast palette), and keeps `accent` for
    interaction. Recipes take a `lift` key and `light` and `high_contrast` variants. Hovers,
    selections, badge changes, new finding rows and the prompt preview's opening ease out, and
    `GubbinsHost.motion` (System, Full or Reduced) sets how much they move. The findings view
    hangs real bullets in its guidance, keeps each metadata fact on one line and fits its list to
    its rows; the prompt preview groups its facts on a card. The icons are from Lucide (ISC).
- A scope's notes (experimental): `GubbinsScope.begin_for(name, subject)`, `elements(count)`,
  `end_with(result)` and `end_with_hash(result_hash)`, and their forms in the native helper, say what
  a call worked on; the figures `scope.<name>.unseen`, `.unchanged`, `.elements` and `.scaling` read
  them. Not held, each costs one branch past the engine's call. A span takes 40 bytes, and the new
  fault `notes_overflowed` says that a frame had more notes than there is room for ([docs/capture.md](docs/capture.md)).
- The advisor (experimental): which rewrite the hot path of a processor or physics finding needs. It
  weighs doing less work, a script fix and C++, but no shader and no worker thread yet, from the
  game's cost scopes and a reading of the GDScript source (`GubbinsAdvisor`, `GubbinsAdvice`,
  `GubbinsStaticRead`). Its rules are data (`GubbinsRewriteRule`, packs in `gubbins/advisor/packs`).
  The hot path is the scope with the most time of its own on the main thread. A call that may run code which the
  script does not show is named as not read, and one that only shares the name of an engine method is
  never counted as the engine's. A hot path whose source was not read, that calls such code, or that
  lacks a figure which a note in the script would give is not known, never not worth it.
  It states the steps to do first, why the other targets were not chosen and its sources, and says
  that a gain is not yet measured while `GubbinsCalibration` holds no ratio: it ships empty. The
  editor's script profiler is not a source, because a plugin cannot read it in Godot 4.8. The sample
  project gains a scene for each kind of advice (`project/advisor/`). What the advisor costs a game is
  not yet measured for this version ([docs/advisor.md](docs/advisor.md)).
- Rewrite prompts: `GubbinsPromptTemplate.kind` (`KIND_FINDING`, `KIND_REWRITE`) with the placeholders
  of a rewrite, and a shipped template for each target (`addons/gubbins/prompts/rewrite/`). The
  findings view shows a finding's rewrite advice and gains **Copy rewrite prompt**
  (`copy_rewrite_prompt`, `rewrite_prompt_copied`), through the same preview.
  `GubbinsScriptedRewriteSource` gives a test or a tool's advice to the view.
- The calibration pairs (`project/calibration/`): four shapes of work in GDScript and C++, checked in
  CI to agree. None is timed yet. Their
  C++ project is an example of an extension built on `GodotNative.cmake`
  ([docs/building.md](docs/building.md)).
