# Drag something

In a paused game, one entry of `do` drags from one place to another. Each is a node or a point of the view:

`input` with `{"do": [{"click": "Bag/Potion", "to": "Belt/Slot2"}]}`

The answer says where the button went up, what is there, and whether a control took what was dragged. The drop is over when the answer
comes, so you can read the result with `inspect` at once. Only an animation of the game needs a `{"wait": 30}` after it.

- It takes 10 physics steps, or as many as `steps` says, and a few more to press and to let go.
- The start is looked up once, when the button goes down. The end is looked up in each step. It must exist, but it may move or
  become visible later.
- A key, an action or the gamepad can go together with it, with `"with": true`. The only click that can is one with `touch2`, and a `move` cannot.
- If the call is cut, the item goes back.
- With `"button": "touch"` a finger swipes: see [touch](touch.md). A node of the world works too: see [world](world.md).

All other entries, and what to do when nothing happens: [input](input.md).
