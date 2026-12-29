# Prove that a change made the game faster

A benchmark runs the same work several times, each time in a process of its own, and compares two versions of the project.

1. Write a benchmark. In this one, `scene` is the slow scene and `figures` has what you expect to change:

   ```ini res://benchmarks/coins.tres
   [gd_resource type="GubbinsBenchmark" format=3]

   [sub_resource type="GubbinsBenchmarkLimit" id="process"]
   figure = "process"
   maximum = 4.0

   [resource]
   id = "coins"
   scene = "res://broken/coin_field.tscn"
   warm_up = 120
   frames = 300
   random_seed = 1
   fixed_fps = 60
   figures = PackedStringArray("nodes_processing")
   limits = Array[GubbinsBenchmarkLimit]([SubResource("process")])
   ```

2. Before the change, save a baseline:

   ```console
   $ godot --headless --path . --script res://addons/gubbins/benchmark/run.gd -- --benchmark=res://benchmarks/coins.tres --runs=6 --save-baseline=before
   benchmark: round 1 of 6, default
   benchmark: round 2 of 6, default
   benchmark: round 3 of 6, default
   benchmark: round 4 of 6, default
   benchmark: round 5 of 6, default
   benchmark: round 6 of 6, default
   **coins**: pass

   | Condition | Figure | Measured | 95 % interval | Limit | Verdict |
   |---|---|---:|---:|---:|---|
   | default | `process` median | 0.000 ms | 0.000 ms to 0.000 ms | 4.000 ms | pass |

   benchmark: the report is in <user folder>/gubbins/benchmark/coins.json
   ```

3. Make one change.
4. Run it again in the same way, and compare:

   ```console
   $ godot --headless --path . --script res://addons/gubbins/benchmark/run.gd -- --benchmark=res://benchmarks/coins.tres --runs=6 --baseline=before
   benchmark: round 1 of 6, default
   benchmark: round 2 of 6, default
   benchmark: round 3 of 6, default
   benchmark: round 4 of 6, default
   benchmark: round 5 of 6, default
   benchmark: round 6 of 6, default
   **coins**: pass

   | Condition | Figure | Measured | 95 % interval | Limit | Verdict |
   |---|---|---:|---:|---:|---|
   | default | `process` median | 0.599 ms | 0.583 ms to 0.619 ms | 4.000 ms | pass |

   **default**

   | Figure | Before | After | Change | Verdict |
   |---|---:|---:|---:|---|
   | `frame` mean | 0.705 ms | 0.651 ms | -0.047 ms (-6.7 %) | No significant change |
   | `frame` median | 0.615 ms | 0.597 ms | -0.021 ms (-3.3 %) | No significant change |
   | `frame` p95 | 1.291 ms | 1.070 ms | -0.201 ms (-15.5 %) | No significant change |
   | `frame` p99 | 1.551 ms | 1.462 ms | -0.125 ms (-8.1 %) | No significant change |
   | `frame` low_1 | 1.801 ms | 1.552 ms | -0.199 ms (-11.0 %) | No significant change |
   | `frame` low_01 | 2.116 ms | 1.692 ms | -0.148 ms (-7.0 %) | No significant change |

   Other figures with no significant change: 6

   benchmark: the report is in <user folder>/gubbins/benchmark/coins.json
   ```

Here nothing was changed between the two, so nothing is faster. Give the user the table as it is.

## Read the result

- **`No significant change`** means that the difference is inside the noise. It does not mean that the two are equal.
- **`No result`** is never a pass. The text says what to correct.
- The exit code is 0 when each limit passed, 1 when one failed, 2 when there is no certain result, and 3 when the benchmark could
  not run. With `--gate`, a figure that became worse fails too. A build server can read this.
- The default is 9 runs. Fewer than 6 give no verdict.
- A baseline is a file in `res://benchmarks/baselines`. It is good only for the same machine and settings.

## Get a fair result

- Do not run anything else at the same time, and run both versions one soon after the other.
- `random_seed` and `fixed_fps` make each run play the same frames.
- A headless run has no GPU figures. Add `--windowed-runs` for those, and ask the user first, because windows open.
- To play into the state that you want to measure, give the benchmark a `starter` script. To compare two settings in one run, give it
  `conditions`. See [the reference](https://github.com/BootBlock/godotGubbins/blob/main/docs/benchmark.md).
