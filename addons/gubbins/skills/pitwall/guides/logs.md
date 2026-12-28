# Read errors, output, a hang and a crash

This scene lights a lamp when it starts, and something is wrong:

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
<record>
> logs {}
<record>
> logs {"kinds": ["output"], "match": "at the quay", "wait_s": 20}
<record>
> session {"action": "stop"}
<record>
```

Read from the first entry down. The first error often causes the rest. The stack trace is below the message, with the
innermost function first. Open that file at that line.

- Without `kinds`, you get errors and warnings. The game's own `print` lines come with `"kinds": ["output"]`.
- `match` gives only the entries that contain a text. It is case-sensitive.
- `after` gives only what is new. Each answer gives the last number. Pass it next time.
- `wait_s` waits up to 50 seconds until an entry fits. An old entry fits too, so pass `after` as well to wait for a new one.
- `(12 times)` means that the same message came 12 times in a row.

## The game hangs

`status` tells you what kind of hang it is:

| `status` says | What it means | What to do |
|---|---|---|
| `not_answering` | The main thread is stuck, or loads something | Find the place as below, then `stop` it |
| `paused` | The game or an agent paused it | `resume` ends an agent's pause. If the game paused itself, look for `get_tree().paused` |
| `stopped_at_error` | A debugger holds the game at a script error | Read `logs`, then correct the error |
| `running` | The game runs, but waits for something | [Read the nodes](inspect.md) that should move |

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true, "args": ["--stuck"]}
<record>
> session {"action": "status", "game": "harbour-4f2a"}
<record>
> session {"action": "stop"}
<record>
```

While the main thread is stuck, `logs` still answers, but you cannot read nodes. Pitwall cannot say in which line a game hangs.
Put a `print` before and after the places you suspect, start the game again, and read its `output`. The last line tells you how
far it came.

## The game ended or crashed

`status` lists the last five games that ended today, with their exit codes. Pass the id of one to `logs`:

```console windows
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true, "args": ["--crash"]}
<record>
> logs {"game": "harbour-4f2a", "match": "CrashHandler", "wait_s": 20}
<record>
```

The crash has its own entry, with the engine's stack trace. Official Godot builds do not name the engine's functions, so also
read the script errors and the last output before the crash, with `"kinds": ["error", "output"]`. Exit code 0 means that the game
ended normally.
