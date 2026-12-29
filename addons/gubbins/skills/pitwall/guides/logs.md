# Read errors and output

This scene lights a lamp when it starts, and something is wrong:

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
harbour-4f2a: running, process frame 6. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. The last log line came 0 s ago. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> logs {}
harbour-4f2a: running, process frame 23. 2 entries, the last number is #4.
#3 error: Node not found: "Pier/Lamp" (relative to "/root/Harbour").
    at: get_node (scene/main/node.cpp:1993)
    _light_the_lamp (res://samples/harbour/harbour.gd:38)
    _ready (res://samples/harbour/harbour.gd:24)
#4 script error: Invalid assignment of property or key 'color' with value of type 'Color' on a base object of type 'null instance'.
    _light_the_lamp (res://samples/harbour/harbour.gd:39)
    _ready (res://samples/harbour/harbour.gd:24)
> logs {"kinds": ["output"], "match": "at the quay", "wait_s": 20}
harbour-4f2a: running, process frame 247. 1 entry, the last number is #5.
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

If the logs do not tell you what is wrong:

- **The game does not answer:** see [hang](hang.md).
- **It runs, but nothing happens:** see [waits](waits.md).
- **It ended or crashed:** see [crash](crash.md).
