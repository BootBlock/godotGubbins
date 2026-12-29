# What is planned

These are not built yet. Those with an issue link to it.

- **A two-way host seam** ([#1](https://github.com/BootBlock/godotGubbins/issues/1)): signals from
  the suite when it is shown or hidden, and when a capture or a benchmark starts (a diagnosis already
  signals each finding that it raises, resolves or verifies); and markers and hints from the game (loading, streaming, a set piece), stored in captures, hitch
  records and the trace, so a spike is read against what caused it.
- **More kinds of diagnostics left on in normal play**
  ([#3](https://github.com/BootBlock/godotGubbins/issues/3)): the core pack finds a log that never
  stops, and log functions that run while their switch is off. Debug overlays are still to come, and so
  are timers, threads and file writes that only diagnostics need
  ([#16](https://github.com/BootBlock/godotGubbins/issues/16)).
- **Measured gains for the advisor** ([#2](https://github.com/BootBlock/godotGubbins/issues/2)), from
  measured pairs of code before and after a rewrite, on each platform.
- **More for headsets:** texel density ([#6](https://github.com/BootBlock/godotGubbins/issues/6)), the
  size of UI text ([#7](https://github.com/BootBlock/godotGubbins/issues/7)), the active LOD
  ([#8](https://github.com/BootBlock/godotGubbins/issues/8)), comfort
  ([#9](https://github.com/BootBlock/godotGubbins/issues/9)) and a gaze heat map
  ([#10](https://github.com/BootBlock/godotGubbins/issues/10)).
- **Later:** hotkeys; an editor dock and a remote mode for a game running on another device; frame
  pacing; a network strip; a bridge to Tracy and Perfetto for engines built with a profiler; and a
  diff of two captures.
