# Ask whether the game keeps its budgets

A budget is the most that a figure may be, such as 16.67 ms for a frame. One watch of the tool `figures` judges the game against all
budgets of the project while you or the user plays.

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true, "args": ["--gulls"]}
[...]
> figures {"action": "watch", "name": "budget", "on": "budget", "names": ["nodes_processing", "orphan_nodes", "frame.mean"], "after_s": 0}
harbour-4f2a: running, process frame 304. The watch budget runs for 120 s. It tells what is over its budget for 2 s. Use the action `events` with `wait_s` for what it sees.
> figures {"action": "events", "wait_s": 20}
harbour-4f2a: running, process frame 632. 1 watch runs, 1 new event. For the record around one, give its `number`.
budget (budget): 1 event, runs, 112.6 s left, 13.3 us a frame.
  budgets (6 s judged): 1 broken: nodes_processing worst 1,104 (budget 1,000). 1 held. 1 not measured: frame.mean (the game has no window).
  only #1: 7.1 s ago, still over its budget, worst nodes_processing 1,104 (budget 1,000)
[...]
> session {"action": "stop"}
[...]
```

Leave `names` out to judge every figure that has a budget. The line `budgets` of the answer has them in these groups:

| Group | It means |
|---|---|
| `broken` | Over its budget for 2 s without a pause, at least once. Each time is an event, with what happened around it |
| `over in short spells` | Over it for more than 1 % of the time and for more than 0.5 s in all, and never long enough to be `broken` |
| `held` | Judged for long enough, and neither of the two. If it was over its budget for a part of that, the line says `not all the time`, for how long, and the worst value |
| `not measured` | Nobody knows, and the reason is in brackets. **It is not held** |

A time such as `only for 10 s` or `judged for 10 s` says that this figure was judged for that time only, and not for all the time at the
start of the line.

## For each run

Give the watch once, at the start of your work, with `each_run`. It needs no running game:

```text
figures {"action": "watch", "name": "budget", "on": "budget", "each_run": true}
```

Pitwall then begins it in each game of this project that it starts or finds. Each answer of `session` `start`, `status` and `stop` has a
line such as this one, and you do not need to ask:

```text
Budgets in this run (42 s judged): 1 broken: nodes_processing worst 1,104 (budget 1,000). 8 held. 3 not measured (the game has no window). Kept watch "budget", `each_run`: end it with `unwatch`.
```

- The watch runs from the first frame to the end of the game, so it takes no `run_s` and no `game`. Use `events` for each break.
- If the user closes the game, the next `status` has the line for the whole run.
- `Not known` is not `held`. It comes after a crash, or if the game did not answer before its end.
- `unwatch` ends it in every game, so leave `game` out. It also ends with this server.
- Every other kind of watch takes `each_run` too.

## What is judged

- Each budget has one figure. The frames a second are judged only if the project has no budget for the time of a frame, because both are
  one fact.
- The wait for the vertical sync or for a frame cap is no cost. A frame that a cap holds is judged by the work in it, also if the cap is
  slower than the budget.
- With vertical sync, the wait for the screen can be inside the time of the drawing. Then nobody knows how long the drawing itself worked.
  Pitwall does not judge such time, and a share or a time over the budget is then `at least`.
- A row is the mean of 0.25 s, and counts for 0.5 s at most. One long load is no break: use a watch on `long_frame` for it. A time
  over the budget is then `at least`.
- The 1 % comes from two scenes of real games, with 300 s for each of four runs, on a computer whose processor was 88 to 98 % busy. With
  30 % of the budget free, no more than 0.5 % of the rows were over it. With 15 % free, one of the scenes was over it for up to 11 % of the
  time, and that was its own work. In a run of 10 s, one row is 2.5 % of the time. So 0.5 s in all is never a spell. Judge for a minute
  or longer if you want a share that you can trust.
- `nodes_processing` is `broken` only after 4 s, not after 2 s. The addon counts the nodes only every 2 s, and one high count does not
  prove that there were too many nodes for 2 s.
- The first 5 s are not judged, because a scene loads then. `after_s` changes that.
- Without a window, or with a minimised one, the frame and the drawing are not measured. Without a window,
  the video memory is not measured either. Other memory and counts still are.
- Nothing is judged while an experiment changes the game, while the game does not run at its own speed, while you pause it, or while the game itself
  asks for it, as in a film or on a loading screen. If the game asks for 10 % of the time or more, the line says so.
- The judge takes about 20 us, four times a second.
- If the graphics tier changes, each budget has its own verdict. A figure that gets its first budget later is judged from then on.

## Where the budgets are

They are in the project, in one file. Without a file of its own, a project has the budgets of the addon, which aim at 60 frames a
second on a desktop computer. So ask the user what the game aims at before you call a figure too high. This is a whole file,
such as `res://my_budgets.tres`:

```text
[gd_resource type="GubbinsBudget" format=3]

[resource]
tiers = {
&"default": {
&"frame_ms": 16.67,
&"work_ms": 12.0,
&"gpu_ms": 12.0,
&"draw_calls": 2000,
&"nodes_processing": 1000,
&"orphan_nodes": 100,
&"video_memory_bytes": 2147483648
},
&"low": {
&"frame_ms": 33.33,
&"video_memory_bytes": 1073741824
}
}
```

The game gives it to the addon as it starts, and names its tier if it has several:

```gdscript
class_name MyHost extends GubbinsHost

func _tier_name() -> StringName:
	return &"low" if is_low else &"default"

# As the game starts:
var host := MyHost.new()
host.budgets = load("res://my_budgets.tres")
GubbinsHost.install(host)
```

- A tier takes from `default` what it does not name.
- Call `host.notify_changed()` after the tier changes.
- The other names are `draw_ms`, `physics_ms`, `process_ms`, `render_cpu_ms`, `fps`, `objects_drawn`, `primitives`, `objects`, `resources`,
  `nodes`, `static_memory_bytes`, `texture_memory_bytes`, `buffer_memory_bytes`, `machine_physical_free_bytes` and `machine_commit_free_bytes`. A
  row of the game's own `GubbinsSource` can name one too.
- To stop the judgement during a film or a loading screen, give `_measures_play()` of the host, which then returns false.

Pitwall never writes this file. If a budget is wrong, tell the user.
