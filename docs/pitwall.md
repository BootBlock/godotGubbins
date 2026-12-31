# Pitwall

Pitwall lets a coding agent look into a running Godot game. The agent's client talks to a small server program over the Model
Context Protocol (MCP), and the server talks to the addon inside the game. It starts and stops games, reads their logs and
nodes, records values over time, uses keys, mouse, touch and gamepad, and takes pictures. It changes no file of the project.

To learn a task, read [the skill](https://github.com/BootBlock/godotGubbins/blob/main/addons/gubbins/skills/pitwall/SKILL.md)
and its guides first.

| Question | Section |
|---|---|
| How do I install it? | [Set it up](#set-it-up) |
| How do I start, stop, pause or step a game? | [session](#session) |
| How do I read errors and output? | [logs](#logs) |
| How do I read nodes, or take a picture? | [inspect](#inspect) |
| How do I record numbers over time? | [watch](#watch) |
| How do I find what makes the game slow? | [performance](#performance) |
| How do I press, click, drag or type? | [input](#input) |
| How does an agent read these pages? | [guide](#guide) |
| What does an error word mean? | [Errors](#errors) |
| What are the limits? | [Sizes](#sizes) |
| What can an agent see and do? | [Privacy and safety](#privacy-and-safety) |
| What is not possible? | [What it cannot do](#what-it-cannot-do) |

## Set it up

Pitwall runs on Windows and Linux, on x86-64 processors.

1. Install the addon in `addons/gubbins`, and open the project in the editor once.
2. Give the server to your client. For Claude Code, in the project's folder:

   ```
   claude mcp add pitwall -- <project>/addons/gubbins/bin/pitwall --project <project> --godot <Godot program>
   ```

   On Windows the program is `pitwall.exe`. Other clients
   take the same program and arguments in their settings. Restart the client if it does not show the new tools.
3. If your client has skills, copy the folder `addons/gubbins/skills/pitwall` into its skills folder. For Claude Code, that is
   `.claude/skills/pitwall` in the project. Without skills, the tool `guide` gives the same pages.

The program is not signed, so Windows or a virus scanner may warn you. Check a release package with its
`.sha256` file.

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
| `headless` | `start`: no window, picture or sound. The view has the size of the project's window, unless the game sets another |
| `in_front` | `start`: window in front, with sound. Default: minimised, without focus, silent |
| `paused` | `start`: hold the game before its first physics step |
| `fixed_time` | `start`: one frame for each physics step, no real time. Two runs get the same times |
| `seed` | `start`: a whole number that fixes the engine's global random numbers |
| `limit_s` | `start`: end a game that is not ready after this time. Default: none |
| `args` | `start`: up to 64 arguments for the game, which it reads with `OS.get_cmdline_user_args()` |
| `frames` | `step`: physics frames to run, 1 to 600. Default 1. The game must be paused |
| `waits` | `status`: also which signals an `await` waits for, and the loops that can wait for the next frame |
| `wait_s` | The longest wait in seconds, up to 50. `start`: for the first frame. Default 50. `status`: see below. `stop`: for the end of the game, at least 5. Default 5 |

- A game that needs longer than `wait_s` to start goes on. Until its link is open, its id is a name such as `starting-4f2a`.
- If the server is killed on Linux, a game that still starts ends 20 seconds after it opens its link, and stays without one.
- With `paused`, `_ready` ran, and no `_process` of a node that a pause stops.
- `seed` works on `randi`, `randf`, `shuffle`, `pick_random` and their like, before the game makes its first node. Still random: a `RandomNumberGenerator`
  without a seed of its own, what follows `randomize()`, the order of threads, and real time in `_process` without `fixed_time`.
- `stop` asks the game to quit. If a game of this server still runs after `wait_s` seconds, the server ends it by force. Give
  more time to a game that saves as it quits. Any other game is only asked.
- `pause` does not affect a pause that the game set itself, and `resume` ends only the agent's pause. Nodes whose process mode is
  "always" keep running, and the answer names the first ten. So does a `create_timer` that the game did not tell to stop.
- After `step`, the game is paused again. It also moves a game that paused itself.
  A `pause` during a step ends it.
- `status` with `wait_s` answers after these real seconds, or when a game is ready, ends, or its main thread does not answer. With `game`, only that
  game counts. It does not wait when no game runs.
- `status` also lists the last five games that ended in a day.
- Answers tell what another agent did to the game in the last minute.
- `status` gives the frames of the last full second that the engine counted. There is no count in the first second. It also gives the
  time of a frame of a second or more, and the age of the last log line from 5 seconds, or if no frame comes.
- `status` names each open window of the game beside its main one, with the text of an `AcceptDialog`. It names no menus or tooltips, and no window
  that a `SubViewport` holds. On Windows it also names a message window of the system, as from `OS.alert`.
- `waits` lists at most 20 signals, with the number of all waits. It finds an `await` on a signal of a node, a running tween or
  the `SceneTree`, but not on one from `add_user_signal`, and none in C#. If the engine does not show these, the answer is "not known".
- `waits` cannot say which function waits: Godot 4.8 does not tell it. An exported game was not tried. The search of 10,000 nodes takes about
  1 ms of each of 20 frames.
- Where something waits for `process_frame` or `physics_frame`, `waits` also lists loops of the loaded scripts that can wait for it, in at most 20
  scripts, and how many there are. Such a loop has the `await`, or calls a function that has it. With a `?`, only that function's name
  fits. None is proved to wait.

| State | Meaning | What answers |
|---|---|---|
| `running`, `paused` | The main thread answers | Every tool |
| `not_answering` | No answer of the main thread in 2 seconds: it hangs or loads | `status`, `logs`, and `stop` for a game that this server started |
| `crashed` | It crashed, and the engine writes its report | The same |
| `stopped_at_error` | A debugger holds the game at a script error | The same |
| `ending` | It closed its link, its process is not gone | `logs` |
| `ended` | The game is gone | `logs` and `watch` `compare`, with the game's id |

## `logs`

Reads the messages of a game, even while it hangs or after it has ended.

| Parameter | Meaning |
|---|---|
| `kinds` | Any of `error`, `warning`, `output`. Default: errors and warnings |
| `match` | Only entries that contain this text. Case-sensitive |
| `after` | Only entries after this number |
| `wait_s` | Wait up to 50 seconds until an entry fits. Pass `after` too, or an old entry answers at once |
| `game` | The id of a game, also of one that ended |

A running game keeps its last 2,000 messages, 1 MiB at most. One message is cut after 16 KiB, with a note of its full length. For a game that
ended, the entries come from its log file: at most the last 1 MiB, for one day. Their numbers are those of the file, so `after`
has no effect. If the user started the game and the project writes no log file, nothing is left to read.

## `inspect`

Reads nodes, or takes a picture. It changes nothing.

| Parameter | Meaning |
|---|---|
| `view` | `tree`, `node`, or `screenshot` where the user allowed it. Required |
| `path` | A node's path, from `/root` or from the current scene. Needed for `node`. For `tree`, where to start. Default `/root` |
| `find` | `tree`: a name with `*` and `?`, `class:Name` or `group:name`. It looks at every depth |
| `depth` | `tree` without `find`: 1 to 32 levels. Default 3 |
| `properties` | `node`: up to 64 names, also `position:x`. Default: the script's variables, the stored properties that differ from the class, groups, and what its signals call |
| `max_side` | `screenshot`: the longest side, 64 to 2048 pixels. Default 1024 |
| `game` | The id of a game |

One answer has at most 50,000 nodes, and says when it leaves some out. A string is cut after 400 characters. A picture is a
PNG file, or WebP where that would be larger than 2 MiB. With the Compatibility renderer, a
picture stops the game briefly, and the answer says for how long.

## `watch`

Records numbers of nodes at each physics step, and says how each one moved and when it left its range.

| Parameter | Meaning |
|---|---|
| `action` | `start`, `read`, `stop` or `compare`. Required |
| `with`, `tolerance` | `compare`: the second game, and how far apart numbers with a fraction may be. Default 0.001 |
| `values` | `start`: 1 to 16 entries with `path` and `property`, and `min`, `max` or both for a range. `position:x` is one part |
| `steps` | `start`: physics steps, 1 to 36,000. Default 600 |
| `may_be_missing` | `start`: accept a node that is not there yet. Without it, a wrong path is refused |
| `wait_s` | `start`, `read`: wait up to 50 seconds for the end of the record, or for the step `to`. Default 50 |
| `from`, `to` | `read`: the values of these steps, at most 2,000 |
| `game` | The id of a game |

A game has one record at a time. It keeps the last one until the next `start`. In a paused game, `start` and
`read` answer at once, and `session` `step` runs the steps. Steps in which the game is paused do not count.

- **When:** at the end of each physics step, after every `_physics_process`, its deferred calls, timers and tweens, and before
  the next `_process`. A body that the physics engine moves has the place with which the step began.
- **What:** numbers, yes (1) and no (0), vectors with their length, colours and quaternions. The range of a vector applies to its
  length. A colour or a quaternion needs one part for a range. Other values are refused.
- **Not a number, and infinite:** always out of the range, and left out of the other figures.
- **A node that ends:** the steps without it are counted. A new node with the same path is recorded from then on. A node that is
  renamed or moved is followed.
- **`compare`:** the first step where the records of two games differ, for each value. It needs the same values and physics
  steps a second. Whole numbers, yes and no have no tolerance.
- **After the game ends:** `compare` can use its last record until it is a day old. Records take at most 64 MiB, and the oldest go
  first. A crash loses a record that still runs.
- **Memory:** 500,000 numbers for the lines of single steps. If a record needs more, the oldest lines are dropped, and the
  answer says how many. The figures cover every step.
- **Cost:** a game without a record does no work for it. In a headless game on a desktop,
  1 value made each step about 25 us longer, and 16 values 25 to 45 us. The answer gives the time in your game.

## `performance`

Lets the rules of Redline judge the running game, and gives their findings and prompts. It changes nothing.

| Parameter | Meaning |
|---|---|
| `action` | `findings`, `prompt` or `rewrite`. Required |
| `finding` | `prompt`, `rewrite`: the id of a rule, or the number of a finding |
| `wait_s` | `findings`: measure up to 50 seconds before the answer. Default 10 where it starts the diagnosis, else 0 |
| `run_s` | `findings`: how long the diagnosis goes on from now, 0 to 3,600 seconds. Default: 120 or longer. 0 stops it |
| `game` | The id of a game |

Nothing is measured before the first call. An open findings view uses the same diagnosis, and neither ends the other. The last
20 ended findings stay. A game without the module `guide` or `advisor` says so.

## `input`

Presses keys, clicks, drags, touches and uses a gamepad in a game that an agent paused. The user's own mouse and keyboard take no part.

| Parameter | Meaning |
|---|---|
| `do` | 1 to 32 entries, each with one of `press`, `key`, `click`, `move`, `pad`, `text` and `wait`. Required. See the guide `input` |
| `steps` | 1 to 600 physics steps to stay down. Default 1, for a drag 10. A call: at most 1,800 in all |
| `wait` | Runs 1 to 600 physics steps without a new input, part of the 1,800 |
| `with` | Begin together with the entry before it |
| `button` | With `click`: `left` (default), `right`, `middle`, or a finger, `touch` or `touch2` |
| `to` | With `click`: the end of a drag, a node or a point |
| `game` | The id of a game |

- **When:** each input goes down and up at the start of a physics step, before any node runs. `is_action_just_pressed` is true in one
  physics step and in one `_process`. The call runs at least two more steps, so the game sees the release.
- **At the end:** everything goes up when the call ends, when the client cancels it, and when somebody pauses or resumes the game. If the
  server is ended by force, the input runs to its end in the game. After 40 seconds the call ends the input.
- **The answer:** what each entry reached, what covers a part of it, and the new log.
- **The game's own pause:** if the game pauses itself during the input, that pause stays after `resume`.
- **The game ends or hangs:** the answer has what the game told last. In a crash, the last entry may be missing.
- **Not proved:** a captured mouse in a window.

## `guide`

Gives a page of the skill, or this one.

| Parameter | Meaning |
|---|---|
| `topic` | `start`, `connect`, `logs`, `hang`, `waits`, `crash`, `inspect`, `performance`, `watch`, `compare`, `input`, `drag`, `world`, `touch`, `picture`, `privacy` or `reference`. Required |
| `section` | A heading of that page, to get only this part. Of `reference`, the topic alone gives the list of its sections |

## Errors

An error begins with one of these words. Its text says what to do next, and its last line names a guide that helps.

| Word | Meaning |
|---|---|
| `no_game` | No game with a link is running, or none has that id |
| `several_games` | Several are running. Pass one of the ids as `game` |
| `start_failed` | The game did not start. The answer has the end of its output |
| `starting` | The game has not opened its link yet. Use `status` with `wait_s` |
| `game_ended` | The game is gone. Its logs can be read |
| `not_answering` | The game did not answer in time: it hangs, loads, or did not quit when it was asked |
| `busy` | Too many calls at once, or another step, input or record is under way. The text says which. Ask again |
| `not_allowed` | The user did not give this permission, or the value is private |
| `not_found` | There is no such node, property, scene or log, or the game has no record |
| `bad_value` | A parameter is wrong, or does not fit the state of the game |
| `no_picture` | The game has no window, or no picture came |
| `cursor_expired` | The page is older than 60 seconds. Ask again without `cursor` |
| `too_long` | The request or the answer is too large. Ask for less |
| `version_differs` | The server and the addon have different versions. Install the same one of both |

## Sizes

| Limit | Value |
|---|---|
| One answer | 8,000 characters, or `max_chars` from 500 to 40,000 |
| Further pages (`cursor`), also of `status` | From a copy, kept for 60 seconds after its last use |
| Calls at the same time | 8, and 3 for one game |

## Privacy and safety

- The link is off until somebody starts the game with `GUBBINS_PITWALL=1` in its environment. The server does this for its own
  games. While it is open, Redline's panel says so. The editor, its Play button, settings and scripts open no link.
- A release library of the addon has no link, so an exported release opens none.
- The link is a local pipe or socket that only your user can open, and each game has a key of its own. Nothing goes over
  the network.
- Paths outside the project, user and computer names, addresses, keys and passwords are removed from text before it leaves the
  game. The filter knows names such as `password` and `api_key`, and common forms of keys, but no list is complete.
  After such a name, the rest of the message is hidden too, with a mark.
  In the log file of a game that ended, everything up to the next error of the engine is hidden. A value that contains a whole
  error of the engine could end that part too early. Read a log yourself before you share it. Pictures are not checked.
- Records of ended games are files for your user only: numbers, and names of nodes and properties.
- A game that the server started ends with the server, also when the server is ended by force.

## What it cannot do

- It cannot say in which line a game hangs.
- It names the engine's functions in a crash only if Godot has its symbols.
- It cannot choose another camera for a picture.
- It cannot make a game find a connected gamepad.
