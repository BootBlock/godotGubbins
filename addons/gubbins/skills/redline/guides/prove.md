# Prove that a change made the game faster

This is about speed. A benchmark runs the same work several times, each time in a process of its own, and compares two versions of the
project.

1. Write a benchmark. In this one, `scene` is the slow scene. The parts `frame`, `work`, `physics`, `process` and `draw`, your cost
   scopes and the hitches are always measured. `figures` has what else you expect to change: `GubbinsFigures.get_ids()` gives every
   name. Hitches need a `warm_up` of 120 or more.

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
   $ godot --headless --path . --script res://addons/gubbins/benchmark/run.gd -- --benchmark=res://benchmarks/coins.tres --save-baseline=before
   [...]
   **coins**: pass

   | Condition | Figure | Measured | 95 % interval | Limit | Verdict |
   |---|---|---:|---:|---:|---|
   | default | `process` median | 0.679 ms | 0.637 ms to 0.754 ms | 4.000 ms | pass |

   benchmark: the report is in <user folder>/gubbins/benchmark/coins.json
   ```

3. Make one change.
4. Run it again in the same way, and compare:

   ```console
   $ godot --headless --path . --script res://addons/gubbins/benchmark/run.gd -- --benchmark=res://benchmarks/coins.tres --baseline=before
   [...]
   **coins**: pass

   | Condition | Figure | Measured | 95 % interval | Limit | Verdict |
   |---|---|---:|---:|---:|---|
   | default | `process` median | 0.636 ms | 0.617 ms to 0.798 ms | 4.000 ms | pass |

   **default**

   | Figure | Before | After | Change | Verdict |
   |---|---:|---:|---:|---|
   | `frame` mean | 0.738 ms | 0.826 ms | +0.078 ms (+10.5 %) | No significant change |
   | `frame` median | 0.631 ms | 0.646 ms | +0.015 ms (+2.4 %) | No significant change |
   | `frame` p95 | 1.424 ms | 1.402 ms | +0.044 ms (+3.1 %) | No significant change |
   | `frame` p99 | 1.715 ms | 1.742 ms | +0.058 ms (+3.4 %) | No significant change |
   | `frame` low_1 | 1.873 ms | 1.851 ms | +0.032 ms (+1.7 %) | No significant change |
   | `frame` low_01 | 2.028 ms | 2.040 ms | +0.021 ms (+1.0 %) | No significant change |

   Other figures with no change to tell: 6

   benchmark: the report is in <user folder>/gubbins/benchmark/coins.json
   ```

Here nothing was changed between the two, so nothing is faster. Give the user the table as it is.

## Read the result

- **`No significant change`** means that the difference is inside the noise. It does not mean that the two are equal.
- **`low_1` and `low_01`** are the mean of the longest 1 % and 0.1 % of the frames. A stutter shows there first. `p99` is only the
  limit that 99 % of the frames stay under, so it can miss one.
- **`Change`** is the middle of the differences between each run before and each run after. So it is not `After` minus `Before`.
- **`No result`** is never a pass. The text says what to correct.
- The exit code is 0 when each limit passed, 1 when one failed, 2 when there is no certain result, and 3 when the benchmark could
  not run. With `--gate`, a figure that became worse fails too. A build server can read this.
- The default is 9 runs. Fewer than 6 give no verdict, and with 6 a table of many figures can say `Too few runs`.
- A baseline is a file in `res://benchmarks/baselines`. It is good only for the same machine and settings.

## Show that the game still does the same

A benchmark does not see a wrong result. Print what the player sees each time it changes, such as a score or a position, in both
versions, with the same seed and with `--fixed-fps`. Compare the two texts line by line: each line that differs is a change of behaviour.

## Get a fair result

- Do not run anything else at the same time, and run both versions one soon after the other.
- `random_seed` and `fixed_fps` make each run play the same frames.
- A headless run has no GPU figures. Add `--windowed-runs` for those. On Windows nobody sees the windows. On other systems they
  open on the screen, so ask the user first.
- To play into the state that you want to measure, give the benchmark a `starter` script. To compare two settings in one run, give it
  `conditions`. See [the reference](https://github.com/BootBlock/godotGubbins/blob/main/docs/benchmark.md#write-a-benchmark).
