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
- The bench scene's options for Redline's conditions, tabs, captures, UI scale, fonts and palettes,
  and `tools/redline_ab.py`, the A/B that measures what Redline costs a game.
