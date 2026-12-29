# Press keys, click and move the mouse

Use `input` when a fault shows only after somebody plays: a menu, a jump, a button. Pause the game first. The call runs the
physics steps that the input needs, and then the game is paused again.

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
harbour-4f2a: running, frame 0. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. The last log line came 0 s ago. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> session {"action": "pause"}
harbour-4f2a: paused by an agent, frame 8.
> input {"do": [{"click": "Bell"}, {"press": "ui_accept", "steps": 3}]}
harbour-4f2a: paused by an agent, frame 31. 2 of 2 inputs sent, in 6 physics steps, physics frames 7 to 12.
click Bell: sent, down for 1 step, at 570, 40, on Button "Bell", /root/Harbour/Bell.
press ui_accept: sent, down for 3 steps.
> logs {"kinds": ["output"], "match": "bell"}
harbour-4f2a: paused by an agent, frame 36. 1 entry, the last number is #6.
#6 output (2 times): The bell rings.
> session {"action": "stop"}
harbour-4f2a: ended, exit code 0. To read its logs, pass this id as `game`.
```

The answer says what was sent and which control got the click. It does not say that it worked. Read the effect with
`inspect`, `logs`, or a picture.

## What `do` takes

Each entry has one of these. They follow each other, at most 32 in a call.

| Entry | What it does |
|---|---|
| `{"press": "jump"}` | Presses an action of the input map |
| `{"key": "Escape"}`, `{"key": "Ctrl+S"}` | Presses a key by its Godot name, with Ctrl, Shift, Alt or Meta |
| `{"click": "Menu/Start"}` | Clicks the middle of a `Control`. If something covers it, nothing is clicked, and the answer names what is in front |
| `{"click": [640, 360], "button": "right"}` | Clicks a point of the view, in the pixels that `global_position` has |
| `{"move": [200, 0], "steps": 20}` | Moves the mouse by so much, spread over the steps |
| `{"wait": 30}` | Runs 30 physics steps with no new input, for example until a menu has opened |
| `{"text": "Ada"}` | Types into the field that has the focus. Click on the field first |

- `steps` is how long it stays down, in physics steps. It stays down longer when no frame was drawn in that time, so that code in
  `_process` sees it too. The answer gives the number.
- `"with": true` begins an entry together with the one before it: `[{"press": "run", "steps": 60}, {"press": "jump", "with": true}]`.
- Everything goes up at the end, also when somebody pauses or resumes the game during the call.
- If an entry cannot be sent, those after it are not sent either. The answer says which and why.

To see what happens during the input, begin a [watch](watch.md) in the paused game, then use `input`, then `read`.

## If nothing happens

- **The code reads the key itself.** An action from `press` does not reach `Input.is_key_pressed` or a check of `event.keycode`. Use `key`.
- **The camera does not turn.** Many games turn it only while they hold the mouse (`MOUSE_MODE_CAPTURED`). A game without a
  window cannot hold it, and the answer to `move` says so. Do not start such a game with a window for this: it may take the user's real mouse.
- **The control does not react.** The answer says when a button is disabled, or does not run now, because of a pause or its process mode.
- **The game's other windows are windows of the system** (`embed_subwindows` is off). While one is open, a click may not
  reach a control of the main window. The answer says so.
- **The code asks for the real mouse,** as with `DisplayServer.mouse_get_position()`. It does not see this input.
- **The user moves the mouse over the game's window.** That input mixes with yours. Use `headless`.

Gamepads, touch and dragging do not work yet. For a node of the game's world, such as a `Node3D`, click on a point of the view.
