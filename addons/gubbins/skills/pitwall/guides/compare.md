# Find the first step where two runs differ

This uses the records of [watch](watch.md).

`compare` finds the first step where two runs differ: one before and one after a change, or one that shows a fault and one that
does not. The first game may have ended. Here the second one has a mended lantern:

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true, "paused": true}
harbour-4f2a: paused by an agent. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. Started 1 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> watch {"action": "start", "values": [{"path": "Pier/Lantern", "property": "brightness"}, {"path": "Boats/Tug", "property": "position:x"}], "steps": 90}
harbour-4f2a: paused by an agent. 0 of 90 physics steps recorded. The game is paused, so the record waits. Use `session` step or `input`, then `read`.
> session {"action": "step", "frames": 90}
harbour-4f2a: paused by an agent. 90 physics frames ran.
> session {"action": "stop"}
harbour-4f2a: ended, exit code 0. To read its logs, pass this id as `game`.
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true, "paused": true, "args": ["--repaired"]}
harbour-9c1e: paused by an agent. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> watch {"action": "start", "values": [{"path": "Pier/Lantern", "property": "brightness"}, {"path": "Boats/Tug", "property": "position:x"}], "steps": 90}
harbour-9c1e: paused by an agent. 0 of 90 physics steps recorded. The game is paused, so the record waits. Use `session` step or `input`, then `read`.
> session {"action": "step", "frames": 90}
harbour-9c1e: paused by an agent. 90 physics frames ran.
> watch {"action": "compare", "game": "harbour-4f2a", "with": "harbour-9c1e"}
harbour-4f2a and harbour-9c1e: the first difference is at step 57, in 1 of 2 values, with the tolerance of 0.001. Pitwall does not compare what a user pressed. It proves nothing unless two runs of the unchanged game are the same up to this step. harbour-4f2a ended 3 s ago. Its record is from its file.
Differs first (step: harbour-4f2a | harbour-9c1e):
  Pier/Lantern brightness
    56: 1 | 1
    57: 0.2 | 1  (differs by 0.8)
The same in these steps:
  Boats/Tug position:x: exactly
> session {"action": "stop"}
harbour-9c1e: ended, exit code 0. To read its logs, pass this id as `game`.
```

1. Let both runs begin equal: `paused` holds each game before its first physics step. A `create_timer` goes on in a pause unless
   the game says otherwise. If step 1 differs, they did not begin equal, or the change works at once.
2. **First compare two runs of the unchanged game.** If these differ at step 20, because of random numbers or real time, then a
   difference after step 20 proves nothing. In `start`, `seed` fixes `randf` and its like, but no
   `RandomNumberGenerator`. `fixed_time` fixes the times of `_process`.
3. Then change the project, run it in the same way, and compare the old run with the new one.

`tolerance` (0.001) is for numbers with a fraction. Whole numbers, yes and no are equal or not. Several values can differ first
in the same step. Their order says nothing about the cause. The answer tells you of different `input` calls. It does not
compare what a user presses.

- **After the game ends:** `compare` can use its last record until it is a day old. Records take at most 64 MiB, and the oldest go
  first. A crash loses a record that still runs.
