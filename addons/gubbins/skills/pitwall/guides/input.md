# Press keys, click, drag, touch and use a gamepad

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
| `{"click": "World/Door"}` | Clicks a `Node2D` or `Node3D` where the camera sees it. See below |
| `{"click": [640, 360], "button": "right"}` | Clicks a point of the view, in the pixels that `global_position` has |
| `{"click": "Bag/Potion", "to": "Belt/Slot2"}` | Drags from the first to the second, a node or a point. It takes 10 steps, or as many as `steps` says |
| `{"click": "Menu/Start", "button": "touch"}` | Taps with a finger. With `to` it swipes. `touch2` is a second finger |
| `{"pad": "A"}` | Presses a button of a gamepad: A, B, X, Y, LB, RB, LT, RT, LS, RS, Back, Start, Guide, Up, Down, Left or Right |
| `{"pad": "left stick", "move": [0, -1], "steps": 30}` | Pushes a stick, `left stick` or `right stick`, from -1 to 1. Up is -1 |
| `{"pad": "RT", "move": 0.5, "steps": 30}` | Presses a trigger by half |
| `{"move": [200, 0], "steps": 20}` | Moves the mouse by so much, spread over the steps |
| `{"wait": 30}` | Runs 30 physics steps with no new input, for example until a menu has opened |
| `{"text": "Ada"}` | Types 1 to 200 characters into the field that has the focus. Click on the field first |

- `steps` is how long it stays down, in physics steps. It stays down longer when no frame was drawn in that time, so that code in
  `_process` sees it too. The answer gives the number.
- `"with": true` begins an entry together with the one before it: `[{"press": "run", "steps": 60}, {"press": "jump", "with": true}]`.
  Another click, a `move` or the finger `touch` cannot go together with a drag. `touch2` can, and so can keys,
  actions and the gamepad.
- Everything goes up at the end, also when somebody pauses or resumes the game during the call.
- If an entry cannot be sent, those after it are not sent either. The answer says which and why.

## A node of the game's world

`click` takes the first point of the node's collision shapes that the camera sees and that no other body and no control covers.
Without a collision shape it takes the middle of what the node draws, or else only its position. The answer says so, and names the body there.
A node in a body, such as its mesh, counts as that body.

- It is not clicked when it is hidden, out of view, or wholly behind another body. The answer says which.
- A game finds what was clicked in one of two ways: the engine tells the body (`_input_event`), or a script sends a ray of its own. Where
  these two meet different bodies, the answer names both.
- In 2D, bodies do not cover each other. The answer names the others at the point.

## Drags, fingers and gamepads

- The start of a drag is looked up once, when the button goes down, and the end in each step. The end must exist, but it may move or become visible later. The answer says where the button went up, what is
  there, and whether a control took what was dragged. If the call is cut, the item goes back.
- Two fingers: `[{"click": [500, 360], "to": [600, 360], "button": "touch"}, {"click": [780, 360], "to": [680, 360], "button": "touch2", "with": true}]`.
- The first finger is a mouse too. The second is none, and neither is the first when the project has `emulate_mouse_from_touch` off. A `Button` reacts to every
  finger, but a control that knows only the mouse does not react to these. They drag no item. The answer says so.
- `DisplayServer.is_touchscreen_available()` still answers for this computer.
- The gamepad is device 0, but `Input.get_connected_joypads()` does not have it. A game that asks that first may ignore it. A real gamepad on
  this computer mixes in.

To see what happens during the input, begin a [watch](watch.md) in the paused game, then use `input`, then `read`.

## If nothing happens

- **The code reads the key itself.** An action from `press` does not reach `Input.is_key_pressed` or a check of `event.keycode`. Use `key`.
- **The camera does not turn.** Many games turn it only while they hold the mouse (`MOUSE_MODE_CAPTURED`). A game without a
  window cannot hold it, and the answer to `move` says so. Do not start such a game with a window for this: it may take the user's real mouse.
- **The control does not react.** The answer says when a button is disabled, or does not run now, because of a pause or its process mode.
- **The game's other windows are windows of the system** (`embed_subwindows` is off). While one is open, a click may not
  reach a control of the main window. The answer says so.
- **The code asks for the real mouse,** as with `DisplayServer.mouse_get_position()`. It does not see this input.
- **The control has a hit area of its own,** such as a click mask. The mouse goes to its middle. Click on a point that is in the area. A finger
  is not told of such an area.
- **The user moves the mouse over the game's window.** That input mixes with yours. Use `headless`.
