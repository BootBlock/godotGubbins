# Pitwall

Pitwall lets a coding agent look into a running Godot game. The agent's client talks to a small server program over the Model
Context Protocol (MCP), and the server talks to the addon inside the game. It starts and stops games, reads their logs and
nodes, records values over time, presses keys, clicks, and takes pictures. It changes no file of the project.

This page is the reference. To learn a task, read [the skill](https://github.com/BootBlock/godotGubbins/blob/main/addons/gubbins/skills/pitwall/SKILL.md)
and its guides first.

## Set it up

Pitwall runs on Windows and Linux, on x86-64 processors.

1. Install the addon in `addons/gubbins`, and open the project in the editor once.
2. Give the server to your client. For Claude Code, in the project's folder:

   ```
   claude mcp add pitwall -- <project>/addons/gubbins/bin/pitwall --project <project> --godot <Godot program>
   ```

   On Windows the program is `pitwall.exe`. Add `--allow-picture` at the end if the agent may take pictures. Other clients
   take the same program and arguments in their own settings. Restart the client if it does not show the new tools.
3. If your client has skills, copy the folder `addons/gubbins/skills/pitwall` into its skills folder. For Claude Code, that is
   `.claude/skills/pitwall` in the project. Without skills, the tool `guide` gives the same pages.

The program is not signed, so Windows or a virus scanner may warn you. To check your download, compare it with the `.sha256`
file beside each release package.

| Argument of the server | Use |
|---|---|
| `--project <folder>` | The project. Default: the nearest folder with a `project.godot`, searching upwards |
| `--godot <file>` | The Godot program that starts a game, not a `.bat` or `.cmd` file. Default: the environment variable `GODOT` |
| `--launcher <command>` | A command that starts Godot, in place of `--godot`. The arguments for Godot follow it |
| `--allow-picture` | The agent may take pictures of the game. A picture can show private things |
| `--allow-hold` | The agent may pause, step, stop and play a game that it did not start |
| `--read-only` | The agent may only read games. `session` has only `status`, and there is no `input` |
| `--version` | Prints the version and ends |

## `session`

Finds, starts and controls games.

| Parameter | Meaning |
|---|---|
| `action` | `status`, `start`, `stop`, `pause`, `resume` or `step`. Required |
| `game` | The id of a game, from `status`. Needed only when several are running |
| `scene` | `start`: a path with `res://` or `uid://`. Default: the main scene |
| `headless` | `start`: no window, no picture and no sound. The view has the size of the project's window, unless the game sets another |
| `in_front` | `start`: the window comes to the front, with sound. Default: minimised, without the focus, silent |
| `args` | `start`: up to 64 arguments for the game, which it reads with `OS.get_cmdline_user_args()` |
| `frames` | `step`: physics frames to run, 1 to 600. Default 1. The game must be paused |
| `waits` | `status`: also which signals an `await` waits for, and the loops that can wait for the next frame. Default: no |
| `wait_s` | `status`: answer after this pause, up to 50 seconds. Default: at once. `stop`: how long the game may take to quit, 5 to 50 seconds. Default 5 |

- `start` waits up to 50 seconds for the game to answer.
- `stop` asks the game to quit. If a game that this server started has not ended after `wait_s` seconds, the server ends
  it by force. Give more time to a game that saves as it quits. Any other game is only asked.
- `pause` does not affect a pause that the game set itself, and `resume` ends only the agent's pause. Nodes whose process mode is
  "always" keep running, and the answer names the first ten.
- `step` runs exactly as many physics frames as you ask, then the game is paused again. A `pause` during a step ends it.
- `status` with `wait_s` waits, and then answers. It answers before that when a game ends or its main thread does not answer. With
  `game`, only that game counts. During the pause it asks each game once a second. The answer says how long it waited.
  It does not wait when no game runs.
- `status` also lists the last five games that ended in the last day.
- `status` gives the frames of the last full second that the engine counted, and the time since the last log line. A game in its
  first second has no count yet. A frame of a second or more makes that count longer, and `status` then gives the time of the frame.
- `status` names each open window of the game beside its main one, with the text of an `AcceptDialog`. It names no menus or tooltips, and no window
  that a `SubViewport` holds. On Windows it also names a message window of the system, as `OS.alert` opens one. On Linux that is not known.
- `waits` lists at most 20 signals, with the number of all waits. It finds an `await` on a signal of a node, a running tween or
  the `SceneTree`, but not on a signal that the game made with `add_user_signal`. The engine does not promise a way to see these, so Pitwall first tries it with a small script of its own. If that fails, the
  answer is "not known". The engine numbers its objects as it makes them, so the first line is probably the oldest wait. Its age
  is not known.
- `waits` cannot say which function waits. The engine keeps the name, but Godot 4.8 gives no script and no extension a way to read it.
- The search with `waits` takes about 1 ms of most frames, and about 20 frames for 10,000 nodes. The engine gives the connections of one signal
  only all at once, so a signal with many of them takes more of one frame. In a test on Windows, a signal with 5,000 connections took
  6 to 8 ms.
- Where something waits for `process_frame` or `physics_frame`, `waits` lists the loops that can wait for it: at most 20 scripts with 8 places each, and
  always the whole number. It names a loop with the `await` in it, and a loop that calls a function with such an `await`, one call away. A `?` means
  that it knows only the name of that function. This is a list of places to look at, and no proof that one of them waits.
- For this list, Pitwall reads the scripts in the project folder, outside the game. The first search of 2,000 scripts took 0.4 s, and a later one
  0.04 s, because it reads only files that changed. The game says which of the scripts it has loaded, and loads none for it. The list says when a file changed after the game loaded it.
- The list may miss scripts inside a scene file or made while the game runs, C#, a signal in a variable, and a loop that is more than one call away.
  It was not tried with an exported game.
- `waits` was not tried with C# or in an exported game. It does not see an `await` in C#.

| State | Meaning | What answers |
|---|---|---|
| `running`, `paused` | The main thread answers | Every tool |
| `not_answering` | The main thread gave no answer in 2 seconds: it hangs or loads | `status`, `logs`, and `stop` for a game that this server started |
| `crashed` | The main thread crashed, and the engine still writes its report. The state is soon `ended` | `status`, `logs`, and `stop` for a game that this server started |
| `stopped_at_error` | A debugger holds the game at a script error | `status`, `logs`, and `stop` for a game that this server started |
| `ended` | The game is gone | `logs`, with the game's name |

## `logs`

Reads the messages of a game, even while it hangs or after it has ended.

| Parameter | Meaning |
|---|---|
| `kinds` | Any of `error`, `warning`, `output`. Default: errors and warnings |
| `match` | Only entries that contain this text. Case-sensitive |
| `after` | Only entries after this number |
| `wait_s` | Wait up to 50 seconds until an entry fits. Pass `after` too, or an old entry answers at once |
| `game` | The id of a game, also of one that ended |
| `cursor`, `max_chars` | See [Sizes](#sizes) |

A running game keeps its last 2,000 messages, 1 MiB at most. One message is cut after 16 KiB, with a note of its full length. For a game that
ended, the entries come from its log file: at most the last 1 MiB, for one day. Their numbers are those of the file, so `after`
has no effect. If the user started the game and the project writes no log file, nothing is left to read.

## `inspect`

Reads nodes, or takes a picture. It changes nothing.

| Parameter | Meaning |
|---|---|
| `view` | `tree`, `node`, or `screenshot` where the user allowed it. Required |
| `path` | A node's path, from `/root` or from the current scene. Needed for `node`. For `tree`, where to start |
| `find` | `tree`: a name with `*` and `?`, `class:Name` or `group:name`. It looks at every depth |
| `depth` | `tree` without `find`: 1 to 32 levels. Default 3 |
| `properties` | `node`: up to 64 names, also `position:x`. Default: the script's variables, and the stored properties that differ from the class |
| `max_side` | `screenshot`: the longest side, 64 to 2048 pixels. Default 1024 |
| `game` | The id of a game |
| `cursor`, `max_chars` | See [Sizes](#sizes) |

One answer has at most 50,000 nodes, and says when it leaves some out. A string is cut after 400 characters. A picture is a
PNG file, or WebP where that would be larger than 2 MiB. With the Compatibility renderer, taking a
picture stops the game briefly. The answer says for how long.

## `watch`

Records numbers of nodes at each physics step, and says how each one moved and when it left its range. It changes nothing.

| Parameter | Meaning |
|---|---|
| `action` | `start`, `read` or `stop`. Required |
| `values` | `start`: 1 to 16 entries with `path` and `property`, and `min`, `max` or both for a range. `position:x` is one part |
| `steps` | `start`: physics steps to record, 1 to 36,000. Default 600 |
| `may_be_missing` | `start`: accept a node that is not there yet. Without it, a wrong path is refused |
| `wait_s` | `start`, `read`: wait up to 50 seconds for the end of the record, or for the step `to`. Default 50 |
| `from`, `to` | `read`: the values of these steps, at most 2,000 of them |
| `game` | The id of a game |
| `cursor`, `max_chars` | See [Sizes](#sizes) |

A game has one record at a time. It keeps the last one until the next `start` or its own end. In a paused game, `start` and
`read` answer at once, and `session` `step` runs the steps. Steps in which the game is paused do not count.

- **When:** at the end of each physics step, after every `_physics_process`, its deferred calls, timers and tweens, and before
  the next `_process`. A body that the physics engine moves has the place with which the step began.
- **What:** numbers, yes (1) and no (0), vectors with their length, colours and quaternions. The range of a vector applies to its
  length. A colour or a quaternion needs one part for a range. Other values are refused.
- **Not a number, and infinite:** always out of the range, and left out of the smallest, the largest and the mean.
- **"Also changes between the steps":** the value was different as the next step began, because `_process` or the physics engine
  changed it. This is never a fault by itself.
- **A node that ends:** the steps without it are counted. A new node with the same path is recorded from then on. A node that is
  renamed or moved is followed.
- **Memory:** 500,000 numbers for the lines of single steps. If a record needs more, the oldest lines are dropped, and the
  answer says how many. The figures cover every step.
- **Cost:** a game without a record does no work for it. In a headless game with 60 steps a second on a desktop computer,
  1 value made each step about 25 us longer, and 16 values 25 to 45 us. The answer gives the time that the record took in your
  game. It counts a little more than the step grows, because it also loads data that the game would load next.

## `input`

Presses keys, actions and mouse buttons in a game that an agent paused, and moves its mouse. The user's own mouse and keyboard take no part.

| Parameter | Meaning |
|---|---|
| `do` | 1 to 32 entries, each with one of `press`, `key`, `click`, `move`, `text` and `wait`. Required. The guide `input` explains them |
| `steps` | In an entry: 1 to 600 physics steps to stay down. Default 1. All entries of a call together: at most 1,800 |
| `wait` | An entry of its own: 1 to 600 physics steps without a new input. It counts in the 1,800 |
| `with` | In an entry: begin together with the entry before it |
| `button` | In an entry with `click`: `left`, `right` or `middle`. Default `left` |
| `game` | The id of a game |

- **When:** each input goes down and up at the start of a physics step, before any node runs. `is_action_just_pressed` is true in one
  physics step and in one `_process`. The call runs at least two steps after the last release, so that the game sees that too.
- **At the end:** everything goes up when the call ends, when the client cancels it, and when somebody pauses or resumes the game. If the
  server is ended by force, the input runs to its end in the game. After 40 seconds the call ends the input.
- **The game's own pause:** if the game pauses itself during the input, that pause stays after `resume`.
- **The game ends or hangs:** the answer has what the game told last. It asks 100 times a second, so in a crash the last entry may be missing.
- **Not proved:** a captured mouse in a game with a window.

## `guide`

Gives a page of the skill, or this one. `topic` is `start`, `connect`, `logs`, `inspect`, `watch`, `input`, `picture`, `privacy` or
`reference`.

## Errors

An error begins with one of these words. Its text says what to do next, and its last line names the guide that helps.

| Word | Meaning |
|---|---|
| `no_game` | No game with a link is running, or none has that id |
| `several_games` | Several are running. Pass one of the ids as `game` |
| `start_failed` | The game did not start. The answer has the end of its output |
| `game_ended` | The game is gone. Its logs can be read |
| `not_answering` | The game did not answer in time: it hangs, loads, or did not quit when it was asked |
| `busy` | Too many calls at once, or another step, input or record is under way. The text says which. Wait for it, then ask again |
| `not_allowed` | The user did not give this permission, or the value is private |
| `not_found` | There is no such node, property, scene or log, or the game has no record |
| `bad_value` | A parameter is wrong, or does not fit the state of the game |
| `no_picture` | The game has no window, or no picture came |
| `cursor_expired` | The page is older than 60 seconds. Ask again without `cursor` |
| `too_long` | The request or the answer is too large. Ask for less |
| `version_differs` | The server and the addon are different versions. Install the same version of both |

## Sizes

| Limit | Value |
|---|---|
| One answer | 8,000 characters, or `max_chars` from 500 to 40,000 |
| Further pages (`cursor`) | From a copy that is kept for 60 seconds after its last use |
| Calls at the same time | 8, and 3 for one game |

## Privacy and safety

- The link is off until somebody starts the game with `GUBBINS_PITWALL=1` in its environment. The server does this for its own
  games. The editor has no link, and neither has a game that you start with its Play button. No project setting and no script
  can open the link.
- A release library of the addon has no link, so nobody can open an exported release through it.
- The link is a local pipe or socket that only your own user can open, and each game has a key of its own. Nothing goes over
  the network.
- Paths outside the project, user and computer names, addresses, keys and passwords are removed from text before it leaves the
  game. The filter knows names such as `password` and `api_key`, and common forms of keys. No such list is complete, so it can
  miss a value. After such a name, the rest of the message is hidden too, with a mark that says so.
  In the log file of a game that ended, everything up to the next error of the engine is hidden. A value that contains a whole
  error of the engine, with its place, could end that hidden part too early. Read a log yourself before you share it. Pictures are not checked at all.
- A game that the server started ends with the server, also when the server is ended by force.

## What it cannot do

- It cannot say in which line a game hangs.
- It names the engine's functions in a crash only when that build of Godot has its symbols.
- It cannot choose another camera for a picture.
- It cannot use a gamepad, touch or drag, and it cannot click on a node that is no `Control` by its path.
