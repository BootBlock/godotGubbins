# Find out why a game ended or crashed

`status` lists the last five games that ended in the last day. It gives the exit code where it is known, or says that the
server ended the game by force. Pass the id of one to `logs`:

```console windows
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true, "args": ["--crash"]}
harbour-4f2a: running, process frame 8. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. The last log line came 0 s ago. Started 0 s ago by this server.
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
