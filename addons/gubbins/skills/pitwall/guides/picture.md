# Take a picture, and compare two

The game needs a window, so start it without `headless`. If `view` does not accept `screenshot`, the user has not allowed
pictures: ask them to add `--allow-picture` to the server's command.

```console drawn
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn"}
harbour-4f2a: running, process frame 0. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. Started 0 s ago by this server.
> session {"action": "pause"}
harbour-4f2a: paused by an agent, process frame 4.
> inspect {"view": "screenshot", "max_side": 512}
harbour-4f2a: paused by an agent, process frame 29. Picture of 512 x 288 pixels, from 1152 x 648, as frame 19 was drawn.
[a picture, image/png]
> session {"action": "stop"}
harbour-4f2a: ended, exit code 0. To read its logs, pass this id as `game`.
```

The answer has the picture itself, not a file, and a line with its size and the number of the frame it shows.

- This works while the window is minimised.
- `max_side` is the longest side in pixels: 1024 by default, 2048 at most. A small picture costs you less.
- You get what the window shows. You cannot choose another camera.
- With the Compatibility renderer, a picture stops the game briefly. Remember that when the user is playing.

## Compare two pictures

1. Pause the game, and take the first picture.
2. Let time pass with `step`, or start the game again with your change.
3. Take the second picture with the same `max_side`, and compare the two by eye.

To reach the same moment in two runs, start both with `paused`, and let the same number of steps pass with `step`. If something
still moves in another way, read its position in both games. A picture shows that something looks wrong. The value of a node tells you why.
