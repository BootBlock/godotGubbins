# Click a node of the game's world

`{"click": "World/Door"}` clicks a `Node2D` or a `Node3D` where the camera sees it. How to send an input: [input](input.md). How to drag: [drag](drag.md).

`click` takes the first point of the node's collision shapes that the camera sees and that no other body and no control covers.
Without a collision shape it takes the middle of what the node draws, or else only its position. The answer says so, and names the body there.
A node in a body, such as its mesh, counts as that body.

- It is not clicked when it is hidden, out of view, or wholly behind another body. The answer says which.
- A game finds what was clicked in one of two ways: the engine tells the body (`_input_event`), or a script sends a ray of its own. Where
  these two meet different bodies, the answer names both.
- In 2D, bodies do not cover each other. The answer names the others at the point.
