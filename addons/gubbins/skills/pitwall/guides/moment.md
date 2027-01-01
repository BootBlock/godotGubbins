# Ask what just happened

Something went wrong a moment ago. The action `before` of the tool `figures` tells what the game did in the last 30 seconds: the figures
of your watch, and one list in the order of time with the messages, the long frames and the events of all your watches. So you see that
an error came first, then a long frame, and then the value that fell.

**A watch must run first**, because the game records nothing without one. Begin one before you make the fault happen again.

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
[...]
> figures {"action": "watch", "name": "dark", "when": "value.lamp < 0.9", "values": [{"name": "lamp", "path": "Pier/Lantern", "property": "brightness"}], "long_frames": true, "run_s": 600}
harbour-4f2a: running, process frame 313. The watch dark runs for 600 s. It judges each frame. Use the action `events` with `wait_s` for what it sees.
> figures {"action": "events", "wait_s": 20}
[...]
> figures {"action": "before"}
harbour-4f2a: running, process frame 715. The last 30 s of your watch.
Four rows a second around now, and one a second further away. Time from now in s | value.lamp
[...]
What happened. Time from now in s:
[...]
-2.00 event #1 of dark began, worst value.lamp 0.200
[...]
> session {"action": "stop"}
[...]
```

## The watch

- It can look at anything: a condition, a log line, a finding or a long frame. The guide `figures` has them all. If you do not know what to look
  for, use one on the log, with the figures that you want to see: `"on": "log", "names": ["frame.mean", "nodes"]`.
- `long_frames` turns on the recorder of long frames. It also times the parts of each frame, which costs the game a little in each one. A
  watch on `long_frame` always has it. Without it, the list says that long frames were not recorded.
- `run_s` is at most 3,600. After the end of the watch, `before` has nothing more to tell.
- If several of your watches run, give the `name` of the one whose figures you want. The list has the events of them all.

## The list

- Times count from now, in seconds: `-4.10` is 4.1 seconds ago. A long frame has the time at which it began.
- It has at most 40 messages: errors first, then warnings, then the newest output. Equal messages in a row are one line with a count. It
  has at most 16 long frames, the longest ones. It says how many it leaves out, and `logs` has the other messages.
- The game keeps its last 2,000 messages, and fewer if they are long. If older ones of that time went, the list says about how many.
- Long frames are known only while the watch runs, and only after about 120 frames, because the recorder compares each frame with those
  before it. The list says from when to when. Messages can be older than the watch.
- The game keeps only the first and the last time of equal messages. What came before and after this time stands below the list.
- A condition that was true before the 30 seconds has a line at their start, with the time since when.

## Around an event

`events` with `number` gives the same list for one event, from 30 seconds before its begin to 5 seconds after it. Times then count from its
begin. Ask for it soon, because the game lets old messages go.
