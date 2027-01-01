# Find what makes the game slow or fills its memory

The tool `performance` lets the rules of Redline judge the running game. The harbour is slow when the gulls are there:

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true, "args": ["--gulls"]}
harbour-4f2a: running, process frame 3. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> performance {"action": "findings"}
harbour-4f2a: running, process frame 1434. 2 findings stand. The diagnosis began 10 s ago and stops in 110 s. `run_s` changes that. Its start took 5 ms of the game's main thread. For the text of one, use the action `prompt` or `rewrite` with its number as `finding`.
#1 CPU-NODES-001 (warning) "Too many nodes process every frame": 0.10 ms a frame, raised 7 s ago. Rewrite advice: not known. No cost scope that this finding can be about ran on the main thread while the hot paths were measured. Put GubbinsScope.begin and GubbinsScope.end around the work that may be slow.
#2 PHYS-JITTER-001 (warning) "Moving bodies jitter: physics is not interpolated": takes no time of a frame, raised 7 s ago.
These rules need more time: MEM-LEAK-001 (16 s), MEM-GROWTH-001 (81 s).
These rules read a figure that has no value in this run, so they can miss a problem: GPU-SHADOW-001 (gpu), GPU-FILL-001 (gpu), GPU-GI-001 (gpu), MEM-VIDEO-001 (counter.video_memory_used, counter.video_memory_budget).
Not measured: `gpu`. The game has no window, so it draws nothing. Start it without `headless` and with `in_front`.
```

The first call starts the diagnosis, waits 10 seconds and lists what the rules found, the costliest first. The diagnosis then goes
on for two minutes, and each further call without `run_s` gives it two minutes again.

- `wait_s` waits longer before the answer. Lost nodes and objects need about 40 seconds, and other memory that grows needs 100.
  A call waits at most 50 seconds, so call again.
- `run_s` sets how long the diagnosis goes on from now, up to an hour. `0` stops it.
- While it runs, the diagnosis costs the main thread about 0.07 ms a frame, and 0.3 MiB of memory. Before the first call and after
  its end it costs nothing. Its start takes about 5 ms on the main thread, and the answer tells the real time.
- Do in the game what is slow, while the diagnosis runs. It judges only what happens in that time.

## Get the text for one finding

`prompt` gives the whole task that the tool itself suggests: what was measured, the likely causes, the fixes with their trade-offs
and how to verify the fix. The user gets the same text from the button **Copy prompt for an agent**.

```console
> performance {"action": "prompt", "finding": "CPU-NODES-001"}
harbour-4f2a: the prompt of finding #1, which stands. Rule CPU-NODES-001, version 1. godotGubbins 0.1.0. The text is a suggestion: measure before you change something.
# Fix a performance problem in this Godot project: Too many nodes process every frame

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **CPU-NODES-001** (version 1, warning, area cpu): Too many nodes process every frame. Find its cause in this project and fix it, then show by measurement that the fix worked.

## What was measured

[...]
> session {"action": "stop"}
harbour-4f2a: ended, exit code 0. To read its logs, pass this id as `game`.
```

- `finding` is the id of a rule or the number of a finding. A rule names its standing finding. If several findings of
  a rule ended, the answer lists their numbers, and you give one of them.
- `rewrite` gives the task to rewrite the slow code of the finding, where the list says `Rewrite advice: ready`. That needs
  cost scopes in the game's scripts.
- The text is a suggestion. Measure the finding yourself before you change something, and again after the change.

## Say whether the text was right

After you used a `prompt` or a `rewrite`, get the form for your verdict. Ask for it in the same game, before you stop it,
because a new game does not know the old findings.

```console
> performance {"action": "verdict", "finding": "1"}
[...]
```

- The form has the rule, the versions and the figures from when the finding was raised. You add the figures after your fix, and say if the
  finding, the cause and the fix were right.
- The tool `figures` reads them, but not `slope(name, 30s)`. For that, read `name` two times, 30 seconds apart, and divide the
  difference by 30.
- Ask for it again if it says that the rule's own check still runs.
- Fill it in also when all was right.
- It sends nothing. If a text of godotGubbins was wrong or weak, file the form as an issue at
  https://github.com/BootBlock/godotGubbins/issues, if your user allows it. The form names nothing of
  your project: keep it so. The form of a rule of your own stays in your project, and says so.

## When the list is short or empty

A short list does not say that all is well. Without the gulls, one finding is left:

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
harbour-4f2a: running, process frame 5. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> performance {"action": "findings"}
harbour-4f2a: running, process frame 1207. 1 finding stands. The diagnosis began 10 s ago and stops in 110 s. `run_s` changes that. Its start took 4 ms of the game's main thread. For the text of one, use the action `prompt` or `rewrite` with its number as `finding`.
#1 PHYS-JITTER-001 (warning) "Moving bodies jitter: physics is not interpolated": takes no time of a frame, raised 7 s ago.
These rules need more time: MEM-LEAK-001 (16 s), MEM-GROWTH-001 (81 s).
These rules read a figure that has no value in this run, so they can miss a problem: GPU-SHADOW-001 (gpu), GPU-FILL-001 (gpu), GPU-GI-001 (gpu), MEM-VIDEO-001 (counter.video_memory_used, counter.video_memory_budget).
Not measured: `gpu`. The game has no window, so it draws nothing. Start it without `headless` and with `in_front`.
> session {"action": "stop"}
harbour-4f2a: ended, exit code 0. To read its logs, pass this id as `game`.
```

Read the lines below it:

- **These rules need more time:** call again with `wait_s`.
- **These rules read a figure that has no value:** a game without a window has no graphics time. Start the game without `headless`.
- **These rules do not apply, or are off:** they never answer in this game.
- **The game was paused:** a paused game does less work. Resume it and call again.
- **The game has fixed time:** its frame rate is not the real one. Start it without `fixed_time`.

The last 20 findings that ended stay in the list, and the first line says how many older ones are gone.
