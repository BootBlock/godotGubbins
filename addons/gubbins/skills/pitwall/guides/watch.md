# Record a value over time

Use `watch` when a value is wrong only for a moment, or when you need to know how it moves. The harbour's lantern looks
fine in one look, but the user says that it flickers:

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
<record>
> watch {"action": "start", "values": [{"path": "Pier/Lantern", "property": "brightness", "min": 0.9, "max": 1}, {"path": "Boats/Tug", "property": "position"}], "steps": 180}
<record>
> session {"action": "stop"}
<record>
```

The range found the fault. The figures of a value tell you that it was wrong, and the steps tell you when. Then read the
script for what happens at that time.

- `values` takes 1 to 16 entries. `position:x` is one part of a value.
- Give `min`, `max` or both where you know what is right. For a vector they apply to its length. For one part, name it.
- `start` waits up to 50 seconds for the end of the record. If the answer says that the record goes on, use `read`.
- The record is in the game. It is gone when the game ends, or when you start the next one.

## An exact number of steps

To see each step from a known moment, `pause` the game first. Then `start` answers at once, and the steps run when you ask:

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
<record>
> session {"action": "pause"}
<record>
> watch {"action": "start", "values": [{"path": "Boats/Tug", "property": "position:x"}], "steps": 30}
<record>
> session {"action": "step", "frames": 30}
<record>
> watch {"action": "read", "from": 28, "to": 30}
<record>
> session {"action": "stop"}
<record>
```

`from` and `to` give the value of each step, at most 2,000 steps in one call.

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
