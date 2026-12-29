# Record a value over time

Use `watch` when a value is wrong only for a moment, or when you need to know how it moves. The harbour's lantern looks
fine in one look, but the user says that it flickers:

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
harbour-4f2a: running, frame 3. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. The last log line came 0 s ago. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> watch {"action": "start", "values": [{"path": "Pier/Lantern", "property": "brightness", "min": 0.9, "max": 1}, {"path": "Boats/Tug", "property": "speed"}], "steps": 180}
harbour-4f2a: running, frame 442. 180 physics steps recorded, physics frames 4 to 183. 1 of 1 value with a range left it. The record took 30 us a step.
Pier/Lantern brightness, range 0.9 to 1
  smallest 0.2 (step 54), largest 1 (step 1), mean 0.96
    OUT OF RANGE in 9 of 180 steps: 54 to 56 (worst 0.2), 114 to 116 (worst 0.2), 174 to 176 (worst 0.2)
Boats/Tug speed
  always 60
> session {"action": "stop"}
harbour-4f2a: ended, exit code 0. To read its logs, pass this id as `game`.
```

The range found the fault. The figures of a value tell you that it was wrong, and the steps tell you when. Then read the
script for what happens at that time.

- `values` takes 1 to 16 entries. `position:x` is one part of a value.
- Give `min`, `max` or both where you know what is right. For a vector they apply to its length. For one part, name it.
- `start` waits up to 50 seconds for the end of the record. If the answer says that the record goes on, use `read`.
- A game keeps its last record. After the game ends, only `compare` can use it, for a day.

## An exact number of steps

To see each step from a known moment, `pause` the game first. Then `start` answers at once, and the steps run when you ask:

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
harbour-4f2a: running, frame 3. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. The last log line came 0 s ago. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> session {"action": "pause"}
harbour-4f2a: paused by an agent, frame 7.
> watch {"action": "start", "values": [{"path": "Boats/Tug", "property": "position:x"}], "steps": 30}
harbour-4f2a: paused by an agent, frame 12. 0 of 30 physics steps recorded. The game is paused, so the record waits. Use `session` step, then `read`.
> session {"action": "step", "frames": 30}
harbour-4f2a: paused by an agent, frame 90. 30 physics frames ran.
> watch {"action": "read", "from": 28, "to": 30}
harbour-4f2a: paused by an agent, frame 96. 30 physics steps recorded, physics frames 7 to 36. Lines of the steps 28 to 30. The record took 31 us a step.
step, physics frame | Boats/Tug position:x
28, 34 | 331
29, 35 | 332
30, 36 | 333
> session {"action": "stop"}
harbour-4f2a: ended, exit code 0. To read its logs, pass this id as `game`.
```

`from` and `to` give the value of each step, at most 2,000 steps in one call. With `to`, `read` waits only for that step.

## Compare two runs

`compare` finds the first step where two runs differ: one before and one after a change, or one that shows a fault and one that
does not. The first game may have ended. Here the second one has a mended lantern:

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true, "paused": true}
harbour-4f2a: paused by an agent, frame 7. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. The last log line came 0 s ago. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> watch {"action": "start", "values": [{"path": "Pier/Lantern", "property": "brightness"}, {"path": "Boats/Tug", "property": "position:x"}], "steps": 90}
harbour-4f2a: paused by an agent, frame 25. 0 of 90 physics steps recorded. The game is paused, so the record waits. Use `session` step, then `read`.
> session {"action": "step", "frames": 90}
harbour-4f2a: paused by an agent, frame 350. 90 physics frames ran.
> session {"action": "stop"}
harbour-4f2a: ended, exit code 0. To read its logs, pass this id as `game`.
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true, "paused": true, "args": ["--repaired"]}
harbour-9c1e: paused by an agent, frame 6. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. The last log line came 0 s ago. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> watch {"action": "start", "values": [{"path": "Pier/Lantern", "property": "brightness"}, {"path": "Boats/Tug", "property": "position:x"}], "steps": 90}
harbour-9c1e: paused by an agent, frame 27. 0 of 90 physics steps recorded. The game is paused, so the record waits. Use `session` step, then `read`.
> session {"action": "step", "frames": 90}
harbour-9c1e: paused by an agent, frame 248. 90 physics frames ran.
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

## What a step shows

Each value is read at the end of a physics step: after every `_physics_process`, its deferred calls, timers and tweens, and
before the next `_process`.

- **`_process` sets the value:** you get what the last frame left. Several physics steps can run between two frames, so the
  value may stand still and then jump. That is no fault. The answer says "also changes between the steps".
- **The physics engine moves the node,** as with a `RigidBody3D`: you get the place with which the step began. It also
  "changes between the steps".
- **The game is paused:** these steps do not count.

## What the answer may say

| Text | Meaning |
|---|---|
| `OUT OF RANGE in 4 of 180 steps: 10 to 12 (worst 9.5), 20 (-3)` | The steps, counted from the start of the record |
| `not a number or infinite` | Always out of the range. These steps are not in the smallest, the largest and the mean |
| `no node in 4 steps` | The node was freed or not there yet. To start before it comes, pass `may_be_missing` |
| `another node with this path from step 35` | The first one ended, and a new one took its place |
| `the node is now /root/...` | It was renamed or moved. The record followed it |
| `The lines of the first 120 steps are dropped` | A record keeps 500,000 numbers. The figures still cover every step |
