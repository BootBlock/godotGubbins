# Find the problems of a scene

This runs a scene, lets the rules judge it, and prints what they found. Give it the scene and the seconds to watch. Most rules need a
condition to hold for some seconds, so give 10 or more. For lost nodes and objects, give 40. For
other memory that grows, give 100:

```console
$ godot --headless --path . --script res://addons/gubbins/tools/find_problems.gd -- res://diagnose/nodes_processing.tscn 8
Findings: 1
CPU-NODES-001, bound by: Waiting: work 0.3 of 6.9 ms
  cost: 0.10 ms a frame
  evidence: nodes_processing = 1,100
  evidence: nodes_physics_processing = 0
  evidence: budget.nodes_processing = 1,000
  evidence: process.mean = 0.33 ms
  check: Find the scripts with _process or _physics_process that are instanced most often (the Remote scene tree while the game runs shows the instances).
  check: For each, ask whether it needs to run every frame, or only on an event, a timer or while visible.
  check: Check the Profiler for script functions called thousands of times a frame.
```

If the game must reach a state first, copy the script to the project, and wait for that state before `acquire`.

## Read the answer

- **bound by** says what limits the frame. `Held by` means that the frame rate is at a limit that somebody set, so a finding is a
  risk and not the cause of a low frame rate. `Waiting` means that most of the frame went outside the work of the game. With a short
  frame, as here, the game has time to spare. With a long one, look for something that holds the main thread.
- **cost** is what the rule takes the problem to cost, in milliseconds a frame, and the costliest finding comes first. For some rules
  it is an estimate: CPU-NODES-001 takes 0.001 ms for each node over the limit. `none in the time of a frame` is a risk
  or takes memory. `not measured` means that nobody can tell. The script prints the cost as it was at the end.
- **evidence** has the figures that the rule read when the finding began, so they can differ from the cost.
  `budget.` is the limit.
- **No findings:** the scene is within its budgets, or the time was too short, or the fault is one that a run without a window
  cannot show. The rules GPU-FILL-001, GPU-GI-001, GPU-SHADOW-001, GPU-COMPILE-001, CPU-DRAWCALLS-001 and MEM-VIDEO-001
  need a window, and the last one also Windows.

## Act on a finding

Run the script with `--prompt` at the end. For each finding you get the whole task: what was measured, the likely causes, the
fixes with their trade-offs, how to verify the fix, and Godot's own pages about it. Follow it from the top.

1. Work through the first checks in the project's code. Name the cause that you can show.
2. [Save a baseline](prove.md) of the scene.
3. Make the fix.
4. Run the script again for the same time. The finding must be gone. Then compare with the baseline.

If the user gave you such a prompt, you have the first step already. In a game that runs already, the `performance` tool of
Pitwall gives the same findings and the same text.

## Which rewrite does a script need?

The advisor reads the script that a cost scope times, and says what to change: less work, a better script, C++, threads or a
shader. It works for a finding about the processor or physics. Put [cost scopes](record.md) around the suspects first. Without a
scope it has nothing to read. Then run the script with `--rewrite`: for each finding you get the task to rewrite its code, or the
reason why there is none. In the findings view, **Copy rewrite prompt** gives the user the same text.
