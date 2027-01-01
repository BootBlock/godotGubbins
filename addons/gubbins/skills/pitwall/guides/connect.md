# Start a game, or read one that is running

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
harbour-4f2a: running, process frame 16. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> session {"action": "status", "game": "harbour-4f2a"}
1 running game with a Pitwall link in godotGubbins sample.
harbour-4f2a: running, process frame 47. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. Started 0 s ago by this server.
> session {"action": "stop"}
harbour-4f2a: ended, exit code 0. To read its logs, pass this id as `game`.
```

The answer begins with the game's id. Without `game`, `status` lists every game of the project, and up to
five that ended in the last day.

## What `status` tells

- The frames are those of the last full second that the engine counted. There is no count in the first second.
- It names each open window beside the main one, with the text of an `AcceptDialog`, but no menus, tooltips or windows in a
  `SubViewport`. On Windows it also names a message window of the system, as from `OS.alert`.

## Start your own game

- `scene` is a path in the project. Without it, the project's main scene starts.
- `headless` starts the game without a window. It is quicker, and enough for logs, nodes and `input`, but there is no
  picture. The view then has the size of the project's window, and the answer says so. A size that the game sets itself stays.
- Without `headless`, the window starts minimised and silent, and does not take the focus. If a script brings it to the
  front, use `headless`. Set `in_front` only when the user asks to watch.
- `args` are for the game, which reads them with `OS.get_cmdline_user_args()`. The engine does not see them.
- `paused` holds the game before its first physics step. Use it with `seed` to
  [compare two runs](compare.md).
- `seed` works on `randi`, `randf`, `shuffle`, `pick_random` and their like, before the game makes its first node. Still random: a `RandomNumberGenerator`
  without a seed of its own, what follows `randomize()`, the order of threads, and real time in `_process` without `fixed_time`.
- `fixed_time` takes the game out of real time: see below.
- `start` waits up to 50 seconds for the first frame. A larger game goes on after the answer: see below.

## A game that needs long to start

The first start of a large game can take longer than one call. The game then goes on, and the answer gives it a name such as `starting-4f2a`.

- Do not start it again. Call `status` with `wait_s` 50 until it is `running`. The answer then gives its id. The first name still works.
- The answer tells the processor time, the megabytes read and the end of the output. If the game does almost nothing for a long time, it probably
  waits for something: read the output. A long load and a loop without an end look the same.
- `stop` ends a game that still starts. `limit_s` in `start` ends it if it is not ready by then. Without `limit_s`, there is no limit.

## A game in fixed time

`fixed_time` gives each frame the length of one physics step, and the engine does not wait for real time. Logic in `_process`
then gets the same times in each run. To compare two runs, use it with `paused` and `seed`. Alone, it saves time: ten seconds
of a small game pass in less than one.

- **Seconds of the game are not real.** `start` and `status` say so. Each `wait_s` is in real seconds, and `status` tells
  how many physics steps ran in its wait.
- **After `resume`, the game runs as fast as it can.** For an exact number of steps, leave it paused and use `step`.
- **Still different from run to run:** threads, loads in the background, files, the network, and a script that reads the clock, as with
  `Time.get_ticks_msec()`. So first compare two runs of the unchanged game.
- **A window slows it,** because the game can still wait for the screen. A frame limit, as with `Engine.max_fps`, does nothing.
- **The game changes its physics steps a second:** a frame is then no longer one step. `status` gives both numbers.

## Read a game that the user started

A game can be read only if it was started with the environment variable `GUBBINS_PITWALL=1`, for example from a terminal. The
game then opens a link that only programs of the same user can reach. A game that is started with the editor's Play button has
no link, so `status` does not list it.

You can read the logs and nodes of such a game. To pause, step, stop or play it, the user must start the server with
`--allow-hold`. Otherwise, start your own game.

## When a game does not start

- **`Godot is not known`:** ask the user to add `--godot <file>` to the server's command, or to set `GODOT`.
- **`has not opened its Pitwall link yet`, for a long time:** check that the addon is in `addons/gubbins`, that the user has opened the project in the editor
  once, and that the project setting `gubbins/modules/remote/enabled` is on.
- **`game_ended`:** the game started and stopped again, often because a scene did not load. Read its `logs`.
- **`action` accepts only `status`:** the server is read-only. Ask the user to start the game with `GUBBINS_PITWALL=1`.
