# Read errors, output, a hang and a crash

This scene lights a lamp when it starts, and something is wrong:

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
harbour-4f2a: running, frame 3. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. The last log line came 0 s ago. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> logs {}
harbour-4f2a: running, frame 8. 2 entries, the last number is #4.
#3 error: Node not found: "Pier/Lamp" (relative to "/root/Harbour").
    at: get_node (scene/main/node.cpp:1993)
    _light_the_lamp (res://samples/harbour/harbour.gd:38)
    _ready (res://samples/harbour/harbour.gd:24)
#4 script error: Invalid assignment of property or key 'color' with value of type 'Color' on a base object of type 'null instance'.
    _light_the_lamp (res://samples/harbour/harbour.gd:39)
    _ready (res://samples/harbour/harbour.gd:24)
> logs {"kinds": ["output"], "match": "at the quay", "wait_s": 20}
harbour-4f2a: running, frame 244. 1 entry, the last number is #5.
#5 output: Tug is at the quay.
> session {"action": "stop"}
harbour-4f2a: ended, exit code 0. To read its logs, pass this id as `game`.
```

Read from the first entry down. The first error often causes the rest. The stack trace is below the message, with the
innermost function first. Open that file at that line.

- Without `kinds`, you get errors and warnings. The game's own `print` lines come with `"kinds": ["output"]`.
- `match` gives only the entries that contain a text. It is case-sensitive.
- `after` gives only what is new. Each answer gives the last number.
- `wait_s` waits up to 50 seconds until an entry fits. An old entry fits too, so pass `after` as well to wait for a new one.

## The game hangs

`status` tells you what kind of hang it is:

| `status` says | What it means | What to do |
|---|---|---|
| `not_answering` | The main thread is stuck, or loads something | Find the place as below, then `stop` it |
| `crashed` | The engine still writes the report of a crash | Read `logs` again after a few seconds |
| `paused` | The game or an agent paused it | `resume` ends an agent's pause. If the game paused itself, look for `get_tree().paused` |
| `stopped_at_error` | A debugger holds the game at a script error | Read `logs`, then correct the error |
| `running` | The game runs, but nothing happens | See [below](#the-game-runs-but-nothing-happens) |

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true, "args": ["--stuck"]}
harbour-4f2a: running, frame 0. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. The last log line came 0 s ago. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> logs {"after": 4, "wait_s": 5}
harbour-4f2a: not_answering, frame 287, no frame for at least 2 s, because the main thread does not answer. No errors or warnings after #4, the last number is #4.
> session {"action": "status", "game": "harbour-4f2a"}
1 running game with a Pitwall link in godotGubbins sample.
harbour-4f2a: not_answering, frame 287, no frame for at least 4 s, because the main thread does not answer. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. The last log line came 7 s ago. Started 9 s ago by this server.
  Open windows of the game: not known, because the main thread does not answer.
> session {"action": "stop"}
harbour-4f2a: did not quit in 6 s, and was ended by force. To read its logs, pass this id as `game`.
```

While the main thread is stuck, `logs` still answers, but you cannot read nodes. Pitwall cannot say in which line a game hangs.
Put a `print` before and after the places you suspect, start the game again, and read its `output`. The last line tells you how
far it came.

Where the main thread waits for `OS.alert`, `status` also gives the title and the text of that message window. It can do so on
Windows only. On Linux, no answer shows such a window: where the main thread does not answer, look for `OS.alert` in the scripts.

## The game runs, but nothing happens

Here the harbour should close when all boats are in, and it does not:

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
harbour-4f2a: running, frame 0. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. The last log line came 0 s ago. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> logs {"kinds": ["output"], "match": "The harbour closes", "wait_s": 10}
harbour-4f2a: running, frame 1462. No lines of output with this `match`, the last number is #5.
> session {"action": "status", "waits": true}
1 running game with a Pitwall link in godotGubbins sample.
harbour-4f2a: running, frame 1492. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. 145 frames in the last second. The last log line came 8 s ago. Started 10 s ago by this server.
  Open waits: 1 `await` on signals of nodes, tweens and the SceneTree. Probably the oldest first, because the engine numbers its objects as it makes them:
    /root/Harbour: boat_arrived
  Which function waits: not known, because the engine does not tell it. Search the scripts for `await` and the name of the signal.
  Not seen: create_timer, add_user_signal, threads, C# and signals of other objects. The game may wait for one of those.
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

## The game ended or crashed

`status` lists the last five games that ended in the last day. It gives the exit code where it is known, or says that the
server ended the game by force. Pass the id of one to `logs`:

```console windows
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true, "args": ["--crash"]}
harbour-4f2a: running, frame 3. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. The last log line came 0 s ago. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> logs {"game": "harbour-4f2a", "match": "CrashHandler", "wait_s": 20}
harbour-4f2a: ended 0 s ago, exit code 3221225501. It ended during this call. 1 entry in its log file. In this file, the text of printerr counts as "output". 1 path or private value was rewritten.
#4 error: CrashHandlerException: Program crashed with signal 4
Engine version: Godot Engine v4.8.stable.official (<token>)
Dumping the backtrace. Please include this when reporting the bug on: https://github.com/godotengine/godot/issues
Load address: 7ff5d91a0000

[...]
-- END OF C++ BACKTRACE --
GDScript backtrace (most recent call first):
    [0] _do_planted_fault (res://samples/harbour/harbour.gd:64)
    [1] _physics_process (res://samples/harbour/harbour.gd:34)
-- END OF GDSCRIPT BACKTRACE --
```

The crash has its own entry: the engine's stack trace, and below it the script's. Official Godot builds do not name the
engine's functions, so start with the script's. Then read the last messages before the crash, with
`"kinds": ["error", "output"]`. Exit code 0 means that the game
ended normally.
