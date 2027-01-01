# When the list of findings is short or empty

A short list does not say that all is well. Without the gulls, one finding is left:

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
harbour-4f2a: running, process frame 5. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> performance {"action": "findings"}
harbour-4f2a: running, process frame 1207. 1 finding stands. The diagnosis began 10 s ago and stops in 110 s. `run_s` changes that. Its start took 4 ms of the game's main thread. For the text of one, use the action `prompt` or `rewrite` with its number as `finding`.
State of the frame: On time. Mean 6.94 ms, slowest 1 % 9.80 ms, work 0.60 ms, budget 16.67 ms.
#1 PHYS-JITTER-001 (warning) "Moving bodies jitter: physics is not interpolated": takes no time of a frame, raised 7 s ago.
These rules need more time: MEM-LEAK-001 (16 s), MEM-GROWTH-001 (81 s).
These rules read a figure that has no value in this run, so they can miss a problem: GPU-SHADOW-001 (gpu), GPU-FILL-001 (gpu), GPU-GI-001 (gpu), MEM-VIDEO-001 (counter.video_memory_used, counter.video_memory_budget).
Not measured: `gpu`, because the game has no window. Start it with `in_front`.
> session {"action": "stop"}
harbour-4f2a: ended, exit code 0. To read its logs, pass this id as `game`.
```

Read the lines below it:

- **These rules need more time:** call again with `wait_s`.
- **These rules read a figure that has no value:** they cannot judge it in this run.
- **These rules do not apply, or are off:** they never answer in this game.
- **The game was paused:** a paused game does less work. Resume it and call again.
- **The game has fixed time:** its frame rate is not the real one. Start it without `fixed_time`.

The last 20 findings that ended stay in the list, and the first line says how many older ones are gone.
