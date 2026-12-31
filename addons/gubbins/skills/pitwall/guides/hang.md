# Find out why a game hangs

`status` tells you what kind of hang it is:

| `status` says | What it means | What to do |
|---|---|---|
| `not_answering` | The main thread is stuck, or loads something | Find the place as here, then `stop` it |
| `crashed` | The engine still writes the report of a crash | Read `logs` again after a few seconds |
| `paused` | The game or an agent paused it | `resume` ends an agent's pause. If the game paused itself, look for `get_tree().paused` |
| `stopped_at_error` | A debugger holds the game at a script error | Read `logs`, then correct the error |
| `running` | The game runs, but nothing happens | See [waits](waits.md) |

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true, "args": ["--stuck"]}
harbour-4f2a: running, process frame 20. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> logs {"after": 4, "wait_s": 5}
harbour-4f2a: not_answering, process frame 288, no frame for at least 2 s, because the main thread does not answer. No errors or warnings after #4, the last number is #5.
> session {"action": "status", "game": "harbour-4f2a"}
1 running game with a Pitwall link in godotGubbins sample.
harbour-4f2a: not_answering, process frame 288, no frame for at least 4 s, because the main thread does not answer. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. The last log line came 7 s ago. Started 10 s ago by this server.
  Its processes have used 0 s of processor time and read 121 MB since the start. They have done almost nothing for 7 s.
  Open windows of the game: not known, because the main thread does not answer.
> session {"action": "stop"}
harbour-4f2a: did not quit in 6 s, and was ended by force. To read its logs, pass this id as `game`.
```

Processes that do almost nothing wait for something, such as a lock. Busy ones load, or run a loop without an end.

While the main thread is stuck, `logs` still answers, but you cannot read nodes. Pitwall cannot say in which line a game hangs.
Put a `print` before and after the places you suspect, start the game again, and read its `output`. The last line tells you how
far it came.

Where the main thread waits for `OS.alert`, `status` also gives the title and the text of that message window. It can do so on
Windows only. On Linux, no answer shows such a window: where the main thread does not answer, look for `OS.alert` in the scripts.
