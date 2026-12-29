# Press keys, click, drag and type

Use `input` when a fault shows only after somebody plays: a menu, a jump, a button. The game must be paused, so start it with
`paused`, or pause it. The call runs the physics steps that the input needs, and then the game is paused again.

For a node of the 2D or 3D world, see [world](world.md). For a finger or a gamepad, see [touch](touch.md).

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true, "paused": true}
harbour-4f2a: paused by an agent, process frame 8. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. The last log line came 0 s ago. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> input {"do": [{"click": "Bell"}, {"press": "ui_accept", "steps": 3}]}
harbour-4f2a: paused by an agent, process frame 46. 2 of 2 inputs sent, in 6 physics steps, physics frames 12 to 17.
click Bell: sent, down for 1 step, at 570, 40, on Button "Bell", /root/Harbour/Bell.
press ui_accept: sent, down for 3 steps.
New in the log:
#6 output (2 times): The bell rings.
> session {"action": "stop"}
harbour-4f2a: ended, exit code 0. To read its logs, pass this id as `game`.
```

The answer says what was sent, which control got the click, and what came into the log. It does not say that it worked. Read the
effect with `inspect` or a picture. A path is as in `inspect`: from `/root`, or from the current scene. The engine counts
process frames and physics frames apart. Both go on in a pause, while the nodes stand still.

## What `do` takes

Each entry has one of these. They follow each other, at most 32 in a call.

| Entry | What it does |
|---|---|
| `{"press": "jump"}` | Presses an action of the input map |
| `{"key": "Escape"}`, `{"key": "Ctrl+S"}` | Presses a key by its Godot name, with Ctrl, Shift, Alt or Meta |
| `{"click": "Menu/Start"}` | Clicks the middle of a `Control`. If something covers it, nothing is clicked, and the answer names what is in front. If something covers another part of it, the answer says so: a player who clicks there does not reach it |
| `{"click": [640, 360], "button": "right"}` | Clicks a point of the view, in the pixels that `global_position` has |
| `{"click": "Bag/Potion", "to": "Belt/Slot2"}` | Drags from the first to the second, a node or a point. It takes 10 steps, or as many as `steps` says |
| `{"move": [200, 0], "steps": 20}` | Moves the mouse by so much, spread over the steps |
| `{"wait": 30}` | Runs 30 physics steps with no new input, for example until a menu has opened |
| `{"text": "Ada"}` | Types 1 to 200 characters into the field that has the focus. Click on the field first |

- `steps` is how long it stays down, in physics steps. It stays down longer when no frame was drawn in that time, so that code in
  `_process` sees it too. The answer gives the number.
- `"with": true` begins an entry together with the one before it: `[{"press": "run", "steps": 60}, {"press": "jump", "with": true}]`.
  Another click or a `move` cannot go together with a drag. Keys, actions and the gamepad can.
- Everything goes up at the end, also when somebody pauses or resumes the game during the call.
- If an entry cannot be sent, those after it are not sent either. The answer says which and why.
- The start of a drag is looked up once, when the button goes down, and the end in each step. The end must exist, but it may move or become
  visible later. The answer says where the button went up, what is there, and whether a control took what was dragged. If the call
  is cut, the item goes back.

To see what happens during the input, begin a [watch](watch.md) in the paused game, then use `input`, then `read`.

## If nothing happens

- **The code reads the key itself.** An action from `press` does not reach `Input.is_key_pressed` or a check of `event.keycode`. Use `key`.
- **The camera does not turn.** Many games turn it only while they hold the mouse (`MOUSE_MODE_CAPTURED`). A game without a
  window cannot hold it, and the answer to `move` says so. Do not start such a game with a window for this: it may take the user's real mouse.
- **The control does not react.** The answer says when a button is disabled, or does not run now, because of a pause or its process mode.
- **The game's other windows are windows of the system** (`embed_subwindows` is off). While one is open, a click may not
  reach a control of the main window. The answer says so.
- **The code asks for the real mouse,** as with `DisplayServer.mouse_get_position()`. It does not see this input.
- **The control has a hit area of its own,** such as a click mask. The mouse goes to its middle. Click on a point that is in the area.
- **The user moves the mouse over the game's window.** That input mixes with yours. Use `headless`.
