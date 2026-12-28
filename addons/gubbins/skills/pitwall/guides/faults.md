# Errors of the tools, and their cures

An error begins with a word, then says what to do next. Its last line names the guide that helps.

```console
> logs {"level": "error"}
<record>
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
<record>
> inspect {"view": "node", "path": "Pier/Lamp"}
<record>
> session {"action": "step"}
<record>
> session {"action": "stop"}
<record>
```

| Word | What it means | What to do |
|---|---|---|
| `no_game` | No game with a link runs, or none has that name | `session`, `start`. For a game that ended, give `game` |
| `several_games` | Several run, and Pitwall does not guess | Give one of the names as `game` |
| `game_ended` | The game is gone | Read its `logs` with its name, then start again |
| `not_answering` | The game's main thread did not answer in 2 seconds | Read `logs`. Ask again if it loads something, or `stop` it |
| `busy` | Another call is in the way | Wait for the other call, then ask again |
| `not_allowed` | The person did not give this right | See [privacy](privacy.md) |
| `not_found` | No such node, scene or log | Take one of the names in the answer, or search with `find` |
| `bad_value` | A parameter is wrong, or does not fit now | The text names the parameter and what it takes |
| `no_picture` | The game has no window, or the picture did not come | Start it without `headless`, or ask again |
| `cursor_expired` | The page is older than 60 seconds | Ask again without `cursor` |
| `too_long` | The answer is too large for the link | Ask for less: see [pages](pages.md) |
| `start_failed` | The game did not start | Read the output in the answer. See [connect](connect.md) |
| `version_differs` | The program and the addon are of different versions | Ask the person to install the same version of both |

## Things that look like a fault

- **My change has no effect.** The game loaded the files as it started. Stop it and start it again.
- **A property is not listed.** It has its default value. Ask for it by name in `properties`.
- **The logs are empty.** You get errors and warnings only. Ask for `"kinds": ["output"]`.
- **A paused game still changes.** Some nodes go on in a pause. The answer to `pause` names them.
- **The game is gone.** It ends when your client closes the server, and a new server does not know the old games as its own.
