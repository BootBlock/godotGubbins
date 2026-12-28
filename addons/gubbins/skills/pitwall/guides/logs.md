# Read errors, output, a hang and a crash

The scene of this example lights a lamp as it starts, and something is wrong:

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
<record>
> logs {}
<record>
> session {"action": "stop"}
<record>
```

Read from the first entry down. The first error is often the cause, and those after it are what follows from it. Below the
text is the stack, with the innermost function first. Open that file at that line.

## Ask for what you need

- Without `kinds`, you get errors and warnings. The game's own `print` lines come with `"kinds": ["output"]`.
- `match` gives only the entries that have a text. It looks at capital and small letters.
- `after` gives only what is new. Each answer says the last number, so give that one next time.
- `wait_s` waits for a new entry, up to 50 seconds. Use it in place of asking again and again.
- An entry that says `(12 times)` came 12 times in a row.

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
<record>
> logs {"kinds": ["output"], "match": "at the quay", "wait_s": 20}
<record>
> session {"action": "stop"}
<record>
```

## The game hangs

`logs` and `status` answer even when the game's main thread stands still. `status` then says `not_answering`, and for how
long. The nodes cannot be read then.

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true, "args": ["--stuck"]}
<record>
> session {"action": "status"}
<record>
> session {"action": "stop"}
<record>
```

Pitwall cannot say in which line a game hangs. Put a `print` before and after the places that you suspect, start again, and
read `output`: the last line tells you how far it came.

## The game ended or crashed

The logs of a game stay for a day after its end. `status` lists the games that ended, and `logs` needs the name of one.

```console windows
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true, "args": ["--crash"]}
<record>
> logs {"game": "harbour-4f2a", "wait_s": 5}
<record>
```

The crash is an entry of its own, with the stack of the engine. An official build of Godot has no names for its own
functions, so read the script errors and the output just before the crash too. An exit code of 0 means that the game ended in
the normal way.
