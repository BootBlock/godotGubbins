# The game runs, but nothing happens

The harbour should close when all boats are in, and it does not:

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
harbour-4f2a: running, process frame 20. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. Started 1 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> logs {"kinds": ["output"], "match": "The harbour closes", "wait_s": 10}
harbour-4f2a: running, process frame 1482. No lines of output with this `match`, the last number is #5.
> session {"action": "status", "waits": true}
1 running game with a Pitwall link in godotGubbins sample.
harbour-4f2a: running, process frame 1502. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. 145 frames in the last second. The last log line came 8 s ago. Started 11 s ago by this server.
  Open waits: 1 `await` on signals of nodes, tweens and the SceneTree:
    /root/Harbour: boat_arrived
  Which function waits: not known, because the engine does not tell it. Search the scripts for `await` and the name of the signal.
  Not seen: create_timer, add_user_signal, threads, C# and signals of other objects. The game may wait for one of those.
Ended in the last day, their logs can be read:
[...]
> session {"action": "stop"}
harbour-4f2a: ended, exit code 0. To read its logs, pass this id as `game`.
```

- **Few frames in the last second:** the game is slow. A script or the drawing takes too long.
- **An open window that takes all input:** the game waits for its button.
- **An open wait:** a function goes on only when the signal comes. Find its `await`, then find out why nobody emits the signal.
- **A wait for `process_frame` or `physics_frame`:** look at the loops in the list. If none fits, search for the `await`.
- **A stopped or paused timer in the list:** its `timeout` does not come by itself.
- **None of these:** the list is not complete, see its last line. [Read the nodes](inspect.md) that should move.

The waits are read while the game runs, a few in each frame, so a wait of one frame may be missing.

## What `waits` finds

- `waits` lists at most 20 signals, with the number of all waits. It finds an `await` on a signal of a node, a running tween or
  the `SceneTree`, but not on one from `add_user_signal`, and none in C#. If the engine does not show these, the answer is "not known".
- `waits` cannot say which function waits. An exported game was not tried. 10,000 nodes take about 1 ms of each of 20 frames.
- Where something waits for `process_frame` or `physics_frame`, `waits` also lists loops of the loaded scripts that can wait for it, in at most 20
  scripts, and how many there are. Such a loop has the `await`, or calls a function that has it. With a `?`, only that function's name
  fits. None is proved to wait.
