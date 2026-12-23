# godotGubbins

A native optimisation suite for Godot 4.8: it measures your game, says what limits it and why,
tells you what to check first and how to fix it, and can hand the finding to a coding agent as a
ready-made prompt.

> **Status: early development.** Redline, Diagnose, Guide, Capture, Counters, Benchmark and the advisor are built and experimental:
> their APIs may change before 1.0.
> The other modules are still to come.

## What it does

- **Redline** (built, experimental), a live performance panel and compact overlay, written in C++
  and drawn in batches to cost a game as little as it can (and nothing at all while hidden). Frame
  time with spikes against your budget, 1 % and 0.1 % lows, engine counters, memory, and its own
  cost shown.
  See [docs/redline.md](docs/redline.md).
- **Diagnose** (built, experimental), a "Bound by" verdict (the frame cap, GPU, CPU rendering, game
  logic, physics, memory, waiting, or a cause of your own; Redline's Overview shows it while Diagnose
  runs) and a rules engine: rules are text
  resources whose triggers, in a small language over the game's figures, are compiled once and
  evaluated once a second; findings are raised and resolved over sustain windows and ranked by what
  they cost. The core rule pack recognises the twelve most common problems: a script-heavy frame, too
  many nodes processing, first-sight pipeline compiles, too many draw calls, shadow cost, overdraw,
  global illumination and volumetrics on weak hardware, physics jitter without interpolation, physics
  cost, leaks, a log that never stops, and log functions that run while their switch is off. Projects
  add rule packs and override shipped rules by id.
  See [docs/diagnose.md](docs/diagnose.md).
- **Guide** (built, experimental), guidance for each finding: what it means, its likely causes, what
  to check first, the fixes and their trade-offs, Godot's own documentation, and a verify clause
  that marks a fix verified once it has held; a self-contained Markdown prompt for a coding agent,
  built from the measured evidence within a size cap, with paths, names, addresses and secrets
  redacted, previewed before it is copied; an evidence bundle (JSON and CSV) to attach to it; and
  the findings view, a themeable control that lists the findings with their guidance and does
  nothing while hidden. A broken sample scene shows it all on a real fault. Projects add guidance
  packs and prompt templates. See [docs/guide.md](docs/guide.md).
- **Capture** (built, experimental), cost scopes for your own code from GDScript, C# and C++
  (`GubbinsScope.begin`/`end`, and a header-only helper for other GDExtensions) that, past the
  engine's call into them, cost one branch until something records them, shown on Redline and read by Diagnose's rules as `scope.<name>`;
  captures of every frame's parts, counters and scope spans on every thread; a hitch recorder that,
  while Redline is open, keeps the frames before and after each spike with their scopes, counters,
  pipeline compiles and scene, and marks it on Redline's graphs; and their export as CSV with
  PresentMon-style columns, JSON, and a Chrome trace that opens in Perfetto. See
  [docs/capture.md](docs/capture.md).
- **Counters** (built, experimental), what the engine does not measure, read once a second on a
  worker thread and only while shown or read by a rule: the game's processor use and private and
  resident memory, the whole machine's processor use, the GPU's load, and the video memory used,
  budgeted and in total, on Windows (PDH, DXGI) and Linux (`/proc`, `/sys`); a figure the platform
  cannot give says why rather than guessing. See [docs/counters.md](docs/counters.md).
- **GPU passes** (built, experimental), the GPU time of each pass of a frame, those your game marks
  and the renderer's own, over a run of a fixed number of frames: every sample, the median, the 95th
  and 99th percentiles and the worst, from a script as a dictionary or JSON. A time that is not known
  says why rather than reading 0. See [docs/gpu_passes.md](docs/gpu_passes.md).
- **Benchmark** (built, experimental), a fixed work measured the same way each time, from the command
  line: each run in a process of its own, limits you set for any figure, and an exit code for a build
  server; named baselines with the conditions they were taken under; and a before-and-after report, as
  a Markdown table and JSON, that says whether a change is beyond the noise of the runs. See
  [docs/benchmark.md](docs/benchmark.md).
- **XR** (in development, not yet run with a headset), a headset's frames as the game and its OpenXR
  runtime time them: the wait, the submission, the prediction, the late frames, and the headset's
  refresh as the frame's budget. It is off unless the project turns it on. See
  [docs/xr.md](docs/xr.md).
- **Advisor** (built, experimental), which rewrite a finding's hot path needs: do less work, fix the
  script, move the work to C++, to worker threads or to a shader, or that no change is worth it.
  It reads the game's cost scopes and the script's source, puts the cheaper changes first, says why
  the others were not chosen, and gives a step-by-step rewrite prompt for a coding agent. It states no
  gain that is not measured, and none is measured yet. See [docs/advisor.md](docs/advisor.md).

## What it will do

- **The rest of the core rule pack.**
- **Measured gains** for the advisor, from the sample project's calibration pairs on each platform.

Rules, guidance, prompt templates, layouts and themes are data you can extend, and your own
`Performance` custom monitors can drive the rules.

## Platforms

Godot 4.8. Windows x86_64 and Linux x86_64. Other platforms may follow later.

## Known issues

- Godot 4.8's headless import (`godot --headless --import`) crashes as it exits when it finds a
  GDExtension for the first time; the editor does not. Its import work is complete, and the next
  run is unaffected. To avoid it in CI, open the project in the editor once, or list the extension
  in `.godot/extension_list.cfg` (one line: `res://addons/gubbins/gubbins.gdextension`) before the
  first headless import.

## Feedback

Bug reports, feature requests and performance problems are very welcome as
[issues](https://github.com/BootBlock/godotGubbins/issues/new/choose). The project does not take
code contributions; [CONTRIBUTING.md](CONTRIBUTING.md) explains why and how to help.

## Building from source

See [docs/building.md](docs/building.md).

## Licence

MIT. See [LICENSE](LICENSE) and [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
