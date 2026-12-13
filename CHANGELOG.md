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
