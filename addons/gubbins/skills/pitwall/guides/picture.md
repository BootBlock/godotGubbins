# Take a picture, and compare two

The game needs a window, so start it without `headless`. If `view` does not accept `screenshot`, the user has not allowed
pictures: ask them to add `--allow-picture` to the server's command.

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

The answer has the picture itself, not a file, and a line with its size and the number of the frame it shows.

- This works while the window is minimised.
- `max_side` is the longest side in pixels: 1024 by default, 2048 at most. A small picture costs you less.
- You get what the window shows. You cannot choose another camera.
- With the Compatibility renderer, a picture stops the game briefly. Remember that when the user is playing.

## Compare two pictures

1. Pause the game, and take the first picture.
2. Let time pass with `step`, or start the game again with your change and pause it.
3. Take the second picture with the same `max_side`, and compare the two by eye.

Two starts never reach the same frame at the same time. If something moves, read its position in both games, and `step` until
they agree. A picture shows that something looks wrong. The value of a node tells you why.
