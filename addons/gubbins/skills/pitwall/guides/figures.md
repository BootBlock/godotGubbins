# Read live figures, and watch for something

The tool `figures` reads what the game measures now, and sets watches. A watch stays in the game and tells you later what happened,
so you do not have to ask again and again.

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
[...]
> figures {"action": "figures", "names": ["frame.mean", "nodes", "gpu"]}
harbour-4f2a: running, process frame 304.
frame.mean: now 6.90 ms, middle 6.90 ms, worst 8.87 ms (290 frames in 2.0 s).
nodes: now 9, middle 9, worst 9 (8 values in 2.0 s).
gpu: now not measured.
Not measured: `gpu`. The game has no window, so it draws nothing. Start it without `headless` and with `in_front`.
> figures {"action": "watch", "name": "dark", "when": "value.lamp < 0.9", "values": [{"name": "lamp", "path": "Pier/Lantern", "property": "brightness"}], "names": ["frame.mean"]}
harbour-4f2a: running, process frame 313. The watch dark runs for 120 s. It judges each frame. Use the action `events` with `wait_s` for what it sees.
> figures {"action": "events", "wait_s": 20}
harbour-4f2a: running, process frame 715. 1 watch runs, 3 new events. For the record around one, give its `number`.
dark (value.lamp < 0.9): 3 events, runs, 117.2 s left, 10.2 us a frame.
  first #1: 2.0 s ago, true for 0.1 s, worst value.lamp 0.200
  last #3: 0.0 s ago, still true, worst value.lamp 0.200
New events:
#1 dark: 2.0 s ago, true for 0.1 s, worst value.lamp 0.200
#2 dark: 1.0 s ago, true for 0.1 s, worst value.lamp 0.200
#3 dark: 0.0 s ago, still true, worst value.lamp 0.200
> session {"action": "stop"}
[...]
```

## Read figures

- Without `names` you get the groups. A part of a name with `*`, such as `gpu*`, finds names.
- `last_s` is how long the call measures: 2 seconds if you do not say it, and at most 10.
- The parts of the frame and `fps` come from **every frame**. Every other figure has 4 values a second, each the mean or the count of
  that time. The answer says which, and how many values there were.
- `worst 1 %` comes only from 300 values or more. A few values cannot tell it. For one long frame, use a watch on `long_frame`.
- `not measured` is not 0. A game without a window, or with a minimised one, has no time of the graphics card, and the
  answer says why. `experiment` can still measure what a change costs the graphics card, because it draws the frames of a
  minimised game itself. Builds without the tool `experiment` gave an old or wrong `gpu` and `render_cpu` for a minimised game.

## Set a watch

`on` says what the watch looks at:

| `on` | An event is | Filters |
|---|---|---|
| `figure` | the time in which `when` is true: one event, however long | `when` |
| `log` | a message. Equal ones are one event with a count | `match` in the message or its stack, `severity` (`error` if you do not say it) |
| `finding` | a new finding of Redline's rules. The watch starts the diagnosis | `match`, `severity` |
| `long_frame` | a frame far longer than the others, or at least `over_ms` long | `match` in its largest part and its top scope, `over_ms` |

- **`when`** compares figures: `frame.mean > 20 and draw_calls > 3000 for 2s`. It has `and`, `or`, `not`, `+ - * /`, `min`, `max`,
  `slope(x, 5s)` (the change a second) and `changed(x)`. With `for 2s` it must be true for 2 seconds, and false for 2 seconds to end.
- **`values`** gives a name to a number of a node: `{"name": "hp", "path": "Main/Player", "property": "health"}`. Then write
  `value.hp < 10`. At most 4. Such a watch judges each frame. All others judge 4 times a second. A read calls the getter of the
  game's script, so a getter with side effects has them in each frame.
- If the node is gone, the value is not measured and the condition is not true. The answer says since when. The watch finds a new
  node at the same path.
- `names` records more figures around each event.
- `run_s` ends the watch: after 120 seconds if you do not say it, and at most 3,600. `after_s` lets the start of a scene pass.
- Each watch tells its own cost. On a fast desktop processor, 8 watches on a figure took 7 microseconds a frame together, and 16
  watches with 4 values of nodes each took 40. That was on a busy machine, without a window. A quiet machine and a drawn game were
  not measured.
- All times are those of a real clock, also while the game is paused, slowed or has fixed time.
- A watch with the same name replaces the old one.

## Ask what came

`events` gives a line for each watch, with the first, the worst and the last event, and then the events that are new to you. An equal message that comes
again is new, with its new count. `wait_s` waits for the next one, and then 2 seconds more for those that follow it. With `number` you get one event with its record: the figures
from 30 seconds before it to 5 seconds after it. The record has 4 rows a second, so a peak between two rows shows only as the worst value.

The events stay after the end of a watch, until the game or this server ends, for the last 16 ended watches. Your watches are your own: another agent on the same game does
not see them, and has its own limits. All agents on one game together have at most 16 watches and 8,192 KiB.

## Limits

The limits keep the answers short and the game's memory small. `limits` lists them, and `set` changes them within their ranges.

| Limit | Usual | Range |
|---|---|---|
| `answer_chars`: characters of one answer. Its first line always comes whole | 4,000 | 500 to 20,000 |
| `chars_in_5_min`: characters of all answers in 5 minutes | 20,000 | 2,000 to 100,000 |
| `answer_events`: new events in one answer | 10 | 1 to 100 |
| `events_a_minute`: new events that a watch keeps in a minute | 30 | 1 to 600 |
| `watches` at once | 8 | 1 to 16 |
| `memory_kib`: for the rows, events and records | 1,024 | 64 to 8,192 |

- If an answer says **on hold**, the condition switches too often. Use a longer `for`, a stricter condition or `match`.
- The user can set lower highest values, which you cannot pass, in the Project Settings `gubbins/remote/limits/answer_chars`,
  `gubbins/remote/limits/chars_in_five_min`, `gubbins/remote/limits/answer_events`, `gubbins/remote/limits/events_a_minute`,
  `gubbins/remote/limits/watches` and `gubbins/remote/limits/memory_kib`.
- A watch takes up to 10 KB for its last 35 seconds, and as much for each record. If the memory is full, old records go first, then old events.
  The first, the worst and the last event always stay. The recorder of long frames has its own memory, which the Project Settings
  of Capture set.
- A log line shows at most 400 characters. A cut one says so. Private values are removed as in every answer.
- The user sees in Redline's panel what you watch, and can end it there.
