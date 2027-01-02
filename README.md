# godotGubbins

A native optimisation suite for Godot 4.8. It measures your game while it runs, shows what limits
the frame rate and why, tells you what to check first and how to fix it, and hands the finding to a
coding agent as a ready-made prompt, with the evidence to back it.

![Redline's panel, the findings view and the overlay for a game with slow frames](docs/images/redline-and-findings.png)

> **Status: early development.** Redline, Diagnose, Guide, Capture, Counters, GPU passes, Benchmark,
> the advisor and Pitwall are built and experimental: their APIs may change before 1.0. XR is in
> development and has not yet run with a headset. There is no packaged release yet; build it from
> source (below). What each module costs a game is not yet measured for this version. Each module's
> page will give the figures once they are.

## What it does

It is one GDExtension library in C++. A hidden board, view or recorder does no work at all, and you can switch each module off. A figure
that cannot be read is never shown as 0 or guessed.

| I want to | Module | Page |
|---|---|---|
| See the frame time, memory and other figures in my game | **Redline** | [redline.md](docs/redline.md) |
| Know what limits the frame rate | **Diagnose** | [bound_by.md](docs/bound_by.md) |
| Have common performance problems found for me | **Diagnose** | [diagnose.md](docs/diagnose.md), [core_rules.md](docs/core_rules.md) |
| Know what to do about a finding | **Guide** | [guide.md](docs/guide.md) |
| Give a finding to a coding agent | **Guide** | [prompts.md](docs/prompts.md), [example_prompts.md](docs/example_prompts.md) |
| Time my own code | **Capture** | [scopes.md](docs/scopes.md) |
| Know why a frame hitched | **Capture** | [hitches.md](docs/hitches.md) |
| Record each frame, and open it in Perfetto or as CSV | **Capture** | [capture.md](docs/capture.md) |
| See the use of the processor, the GPU and the video memory | **Counters** | [counters.md](docs/counters.md) |
| Time a GPU pass | **GPU passes** | [gpu_passes.md](docs/gpu_passes.md) |
| Prove that a change made the game faster, also on a build server | **Benchmark** | [benchmark.md](docs/benchmark.md) |
| Know whether a script needs C++, threads or a shader | **Advisor** | [advisor.md](docs/advisor.md) |
| Let a coding agent start, read and play my game | **Pitwall** | [pitwall.md](docs/pitwall.md), [budget_watch.md](docs/budget_watch.md) (its cost) |
| Measure a game on a headset (not yet tried with one) | **XR** | [xr.md](docs/xr.md) |
| Choose the light or the high-contrast look | | [theme.md](docs/theme.md) |

New to this? Follow [the first steps](docs/first_steps.md), from a slow game to a proved gain. Rules, guidance, prompts, layouts
and budgets are data, so a project can add its own. [What is planned](docs/planned.md) is not built yet, and
[the proofs](docs/proofs.md) say what the tests check.

## Working with a coding agent

- **An agent with skills:** copy the folders of [`addons/gubbins/skills`](addons/gubbins/skills) into its skills folder. For
  Claude Code, that is `.claude/skills` in the project. The skill `redline` finds a performance problem, and proves that a change
  made the game faster. The skill `pitwall` is for errors, wrong behaviour and input.
- **An agent that can use tools:** [Pitwall](docs/pitwall.md) lets it look into the running game.
- **Any other agent:** press **Copy prompt for an agent** on a finding, and paste [the prompt](docs/prompts.md). It is plain Markdown.
  Private paths and names are taken out first, and you see the text before it is copied.

![The preview of a prompt, ready to copy](docs/images/prompt-preview.png)

## Quick start

There is no packaged release yet, so build the library first (below). Then:

1. Put the addon and the library that you built into your project. This replaces `addons/gubbins/` in
   the project:

   ```
   python tools/stage_project.py --bin <build folder>/addons/gubbins/bin --project <your project>
   ```

   Godot loads a GDExtension by itself: there is no plugin to enable.
2. Show the panel and the overlay over your game:

   ```gdscript
   var layer := CanvasLayer.new()
   add_child(layer)

   var panel := GubbinsPanelView.new()
   panel.size.x = 440
   panel.set_anchors_and_offsets_preset(Control.PRESET_LEFT_WIDE, Control.PRESET_MODE_KEEP_WIDTH, 16)
   layer.add_child(panel)

   var overlay := GubbinsOverlay.new()
   overlay.corner = GubbinsOverlay.CORNER_TOP_RIGHT
   layer.add_child(overlay)
   ```

3. Add the findings view on the same layer, beside the panel:

   ```gdscript
   var view := GubbinsFindingsView.new()
   view.position = Vector2(472, 16)
   view.size = Vector2(440, 600)
   layer.add_child(view) # with no diagnosis given, it makes its own from the project's rule packs
   ```

4. Show and hide each with `visible`. Bind that to a key or a debug menu of your own: the suite
   ships no hotkeys yet. A hidden board or view stops all of its work.

The sample project in `project/` shows it all: its main scene (`project/demo/demo.tscn`) puts the
panel and the findings view over a broken scene with one fixable fault, and `project/diagnose/`
holds one scene for each core rule.

**Building.** CMake and Ninja over godot-cpp, with a C++20 compiler (MSVC on Windows, GCC or Clang
on Linux) and Python. See [docs/building.md](docs/building.md).

## Platforms

Godot 4.8. Windows x86_64 and Linux x86_64. Other platforms may follow later.

## Known issues

- Godot 4.8's headless import (`godot --headless --import`) crashes as it exits when it finds a
  GDExtension for the first time; the editor does not. Its import work is complete, and the next run
  is unaffected. To avoid it in CI, open the project in the editor once, or list the extension in
  `.godot/extension_list.cfg` (one line: `res://addons/gubbins/gubbins.gdextension`) before the
  first headless import.

## Feedback

Bug reports, feature requests and performance problems are very welcome as
[issues](https://github.com/BootBlock/godotGubbins/issues/new/choose). The project does not take
code contributions; [CONTRIBUTING.md](CONTRIBUTING.md) explains why and how to help.

## Licence

MIT. See [LICENSE](LICENSE) and [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).

© Joe Cox, 2026 - 2027
