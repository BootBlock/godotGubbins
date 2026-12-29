# Use fingers and a gamepad

These are entries of `do`. How to send them: [input](input.md).

## Fingers

`{"click": "Menu/Start", "button": "touch"}` taps with a finger. With `to` it swipes. `touch2` is a second finger.

- Two fingers: `[{"click": [500, 360], "to": [600, 360], "button": "touch"}, {"click": [780, 360], "to": [680, 360], "button": "touch2", "with": true}]`.
- The first finger is a mouse too. The second is none, and neither is the first when the project has `emulate_mouse_from_touch` off. A `Button` reacts to every
  finger, but a control that knows only the mouse does not react to these. They drag no item. The answer says so.
- `DisplayServer.is_touchscreen_available()` still answers for this computer.
- A finger cannot go together with a drag of the mouse, but `touch2` can.
- A finger is not told of a hit area that a control has of its own, such as a click mask.

## Gamepads

| Entry | What it does |
|---|---|
| `{"pad": "A"}` | Presses a button of a gamepad: A, B, X, Y, LB, RB, LT, RT, LS, RS, Back, Start, Guide, Up, Down, Left or Right |
| `{"pad": "left stick", "move": [0, -1], "steps": 30}` | Pushes a stick, `left stick` or `right stick`, from -1 to 1. Up is -1 |
| `{"pad": "RT", "move": 0.5, "steps": 30}` | Presses a trigger by half |

The gamepad is device 0, but `Input.get_connected_joypads()` does not have it. A game that asks that first may ignore it. A real gamepad
on this computer mixes in.
