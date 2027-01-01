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

## Let the user mark a moment

The user sees what no figure shows: a camera that jerks, a wrong light. Let them press a key as they see it.

```text
figures {"action": "watch", "name": "odd", "on": "person", "names": ["frame.mean"], "run_s": 1800}
```

- The game shows a small card at the top for the whole time of the watch: press F9 when something feels wrong. **Tell the user the key**
  that the answer names. After a press, the card says that it is noted.
- Each press is an event with the time, the scene, and the camera with its place. `events` with `wait_s` waits for it. Then `events` with its
  `number` gives what came before. A second press within 1 second belongs to the same event.
- If the user allowed pictures (`--allow-picture`), each event has a picture of the last frame that was drawn before the press, with its longest
  side at most 1,024 pixels. Get it with `{"action": "events", "number": 3, "picture": true}`. It can show the card of Pitwall at the top, which is
  not a part of the game. The game keeps the last 4. The Compatibility renderer stops the game for some milliseconds to take one, just after the
  press, and the event then says so.
- Without `key`, the watch takes the first free key of F9, F11, Pause and ScrollLock. `key` can be another one, such as `Ctrl+Shift+F9`, or a
  button of a gamepad, such as `pad Back`. The watch refuses a key that an action of the
  input map has, and `Ctrl+Shift+F9` too if an action is on Ctrl or Shift.
- **The game gets the key too.** A key that a script reads itself, without an action, is not known here. Name such keys in the Project
  Setting `gubbins/remote/keys_in_use`. `gubbins/remote/mark_key` is the key to try first.
- It records the long frames, unless `long_frames` is false.
- It needs a window, and is not available in a headset.
- A key that you send with `input` counts too.

## Around an event

`events` with `number` gives the same list for one event, from 30 seconds before its begin to 5 seconds after it. Times then count from its
begin. Ask for it soon, because the game lets old messages go.
