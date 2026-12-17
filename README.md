# godotGubbins

A native optimisation suite for Godot 4.8: it measures your game, says what limits it and why,
tells you what to check first and how to fix it, and can hand the finding to a coding agent as a
ready-made prompt.

> **Status: early development.** The first module, Redline, is built and experimental: its API
> may change before 1.0. The other modules are still to come.

## What it does

- **Redline** (built, experimental), a live performance panel and compact overlay, written in C++
  and drawn in batches to cost a game as little as it can (and nothing at all while hidden). Frame
  time with spikes against your budget, 1 % and 0.1 % lows, engine counters, memory, and its own
  cost shown.
  See [docs/redline.md](docs/redline.md).

## What it will do

- **Diagnosis.** A "Bound by" verdict (GPU, CPU rendering, game logic, physics, memory, waiting)
  and rules that recognise common problems, each with guidance: what it means, what to check
  first, the fixes and their trade-offs, and how to verify the fix.
- **Prompts for an agent.** Every finding can be copied as a self-contained prompt for a coding
  agent, built from the measured evidence, previewed before it is copied, with paths and names
  redacted.
- **Capture.** Cost scopes for your own code, a hitch recorder, and export to CSV, JSON and
  Chrome trace.
- **GDExtension advisor.** From measured evidence, whether moving a script to native code would
  pay off (and when a cheaper GDScript fix comes first), with a step-by-step rewrite prompt.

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
