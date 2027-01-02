# "Bound by": what limits the frame rate

Redline's panel shows this verdict on its Overview, and each finding has it. It is a part of [Diagnose](diagnose.md).
Stability: **experimental** (its API may change before 1.0).

## The verdict

"Bound by" judges what holds the frame rate back, over a window of 2.5 seconds, so the text holds
still long enough to read. It is fed four times a second with the mean of the frames since the last
sample (the frame and its physics, process and draw), the GPU's time of the main view, and the value
of each host row (below). The rules, first match wins:

1. Nothing measured yet: "Measuring".
2. The mean frame is no more than 5 % over the cap's interval and no more than 15 % under it (the frame cap, vertical sync or a
   headset's refresh, from the host's `frame_cap_ms`): **held by** the cap ("Held by VSync at 144 FPS"),
   whatever else is busy.
3. The mean frame is over the frame budget (the host's `budget("frame_ms", tier)`) and there is a
   shortfall of memory ([below](#when-memory-is-short)): **memory** ("Memory: 0.6 GB available"), or failing that
   **video memory** ("Video memory 93% full").
4. The GPU was measured and its mean is at least 85 % of the frame: **GPU** ("GPU: 14.0 of
   16.7 ms").
5. Physics, process and draw together are under 60 % of the frame: **waiting** on something outside
   the game, such as the machine's load or the display's pacing ("Waiting: work 9.0 of 35.9 ms").
6. Otherwise the largest part (physics, then draw, then process on a tie): **physics**, **CPU
   rendering** or **game logic**, unless a host row spent inside that part has a mean of at least
   half of it, when the verdict names that row ("Streaming: 6.0 of 20.0 ms").

## A cause of your own

A `GubbinsRowSpec` of a registered source can say which part of the frame its
milliseconds are spent inside (`frame_part`: physics, process or draw). A game whose world streamer
runs inside the process step declares its streamer's time that way, and "Bound by" then tells
streaming apart from the rest of the game's logic. Every text passes the host's `translate`.

## Give your own verdict

The frame budget, the cap and the memory pressure are the host's (`GubbinsHost`), so
a game keeps its own rules: `_budget`, `_frame_cap_ms`, `_frame_cap_name` (what the cap is called;
by default "VSync", "the headset" or "the frame cap") and `_memory_pressure`, whose dictionary gives
`system_shortfall` and `video_shortfall` in bytes and may give the figures the text shows:
`available_bytes` (else the machine's free RAM), `video_used_bytes` and `video_bytes`.

## Say when the game is not to be judged

A film with fixed steps, a benchmark or a loading screen says nothing about how the game plays. Give `_measures_play()`, and
return false as long as one of them runs. By default it is true. A watch of [Pitwall](pitwall.md) on the budgets then does not judge the
game, and its answer says for how much of the time the game asked for that.

## When memory is short

A game needs no code for this. The machine is short when its free RAM or its free commit memory is below its budget
(`machine_physical_free_bytes`, `machine_commit_free_bytes`: 512 MiB unless your budgets name another amount, and 0
for never). The graphics card is short when the game uses more video memory than the system gives it, which only
Windows says, and which needs the module Counters. A figure that the system does not give is never a shortfall.

The findings `MEM-PRESSURE-001` (RAM), `MEM-COMMIT-001` and `MEM-VIDEO-001` say the same after five seconds, also while the frame rate is
good. A game can then make its own caches smaller:

```gdscript
diagnosis.finding_raised.connect(func(finding: GubbinsFinding) -> void:
	if finding.get_rule_id() in ["MEM-PRESSURE-001", "MEM-COMMIT-001", "MEM-VIDEO-001"]:
		my_cache.shrink())
```

Do not let the game depend on it: a player's copy may run without the addon. A cache needs a largest size of its own.

The free memory takes a worker thread 70 µs a second, and the video memory 0.4 µs. The main thread judges both in 6 to
22 µs, once in 2.5 seconds. All of it runs only while something shows or judges the figures (Windows 11, Intel
Core i9-13900K).

## In the panel

The figure `bound_by` is a text row of the shipped Overview, under its graph of the
parts of the frame. It holds the sampler and the main view's render-time probe only while it
is shown, and a span the panel was hidden for never counts. **For a script**, `GubbinsBoundBy`
judges figures you feed it (a benchmark, a fly-through, a test of your host) with the same rules and
text.

## Switching it off

"Bound by" is Diagnose's: its figures (`bound_by` and `bound_by.<cause>`) are a
family the module adds to the figure catalogue as it starts. Redline needs only the core, so with
Diagnose switched off (`gubbins/modules/diagnose/enabled`) or not built (`GUBBINS_MODULE_DIAGNOSE=OFF`)
the panel loads the shipped Overview without the row, quietly, and holds nothing for it: the
catalogue knows the ids as Diagnose's (`GubbinsFigures.get_missing_module("bound_by")` is
`diagnose`), so a layout or a pin that names one leaves it out, while an id no one knows is still
shown as such.
