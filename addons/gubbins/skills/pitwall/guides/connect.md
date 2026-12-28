# Find a game, or start one

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
<record>
> session {"action": "status"}
<record>
> session {"action": "stop"}
<record>
```

The first word of each answer is the name of the game. When several games run, give it as `game`. With one game, leave it out.

## Start a game of your own

- `scene` is a path in the project. Without it, the project's main scene starts.
- `headless` gives a game without a window. It is quicker, and it is all you need for logs and nodes. It has no picture.
- Without `headless`, the window starts minimised, never takes the focus, and has no sound, so it does not disturb the person
  at the computer. Set `in_front` only when the person asks to watch.
- `args` go to the game itself, which reads them with `OS.get_cmdline_user_args()`. They are not arguments for the engine.
- `start` answers when the game does, after 50 seconds at most. If it fails, the answer has the end of the game's output.
- The game ends together with your client. You can also end it with `stop`.

## Read a game that a person started

A game can be read only if it was started with the environment variable `GUBBINS_PITWALL=1`. It then appears in `status`
without the words "by this server". You can read its logs and nodes. To pause, step or stop it, you need a right that the
person gives with `--allow-hold`. If they did not, start a game of your own.

## When no game can be started

| The answer says | What to do |
|---|---|
| Godot is not known | Ask the person to add `--godot <file>` to the server's command, or to set `GODOT` |
| The game did not open its link | Check that the addon is in `addons/gubbins`, and that the project was opened in the editor once |
| The game ended before it opened its link | Read the output below that line. A wrong scene or a broken project stops here |
| `action` must be one of: status | The server was started with `--read-only`. Ask the person to start the game |
