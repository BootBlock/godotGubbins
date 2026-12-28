# Take a picture, and compare two

The person must allow pictures with `--allow-picture`. Without it, `inspect` has no view `screenshot`. The game needs a
window, so start it without `headless`.

```console drawn
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn"}
<record>
> session {"action": "pause"}
<record>
> inspect {"view": "screenshot", "max_side": 512}
<record>
> session {"action": "stop"}
<record>
```

The picture comes beside the text. The text says its size, the size of the game's window, and the number of the frame that
it shows.

- The window may be minimised. The picture still comes, and the person sees nothing of it.
- `max_side` is the longest side in pixels: 1024 by default, 2048 at most. A small picture costs you less. Take a large one
  only for small details.
- The picture has only what the window shows. There is no choice of camera.

## Compare two pictures

1. Pause the game, so that nothing moves.
2. Take the first picture.
3. Let a known number of frames pass with `step`, or start the game again with your change and step to the same place.
4. Take the second picture with the same `max_side`.

Say what differs, and check it in the nodes. A picture shows that something looks wrong. The value of a node says why.
