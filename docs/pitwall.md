# Pitwall

Pitwall lets a coding agent look into a running Godot game. A small program, the server, speaks the Model Context Protocol to
the agent's client. A part of the addon in the game answers it. The server starts and stops games, reads their logs and their
nodes, and takes pictures. It changes no file of the project and no value in the game.

This page is the reference. To learn a task, read [the skill](https://github.com/BootBlock/godotGubbins/blob/main/addons/gubbins/skills/pitwall/SKILL.md)
and its guides first.

## Set it up

1. Install the addon in `addons/gubbins`, and open the project in the editor once.
2. Give the server to your client. For Claude Code, in the project's folder:

   ```
   claude mcp add pitwall -- <project>/addons/gubbins/bin/pitwall --project <project> --godot <Godot program>
   ```

   Other clients take the same program and arguments in their own settings. On Windows the program is `pitwall.exe`.
3. If your client has skills, copy or link the folder `addons/gubbins/skills/pitwall` into its folder of skills. For Claude
   Code, that is `.claude/skills/pitwall` in the project. Without skills, the tool `guide` gives the same pages.

The program has no signature, so Windows or a virus scanner may show a warning. Each release has a `.sha256` file beside its
package, to compare with your download.

| Argument of the server | Use |
|---|---|
| `--project <folder>` | The project. Default: the nearest folder upwards that has `project.godot` |
| `--godot <file>` | The Godot program that starts a game. Default: the environment variable `GODOT` |
| `--launcher <command>` | A command that starts Godot, in place of `--godot`. The arguments for Godot follow it |
| `--allow-picture` | The agent may take pictures of the game. A picture can show private things |
| `--allow-hold` | The agent may pause, step and stop a game that it did not start |
| `--read-only` | The agent may only read games. `session` has only `status` |
| `--version` | Prints the version and ends |

## `session`

Finds, starts and controls games.

| Parameter | Meaning |
|---|---|
| `action` | `status`, `start`, `stop`, `pause`, `resume` or `step`. Required |
| `game` | The name of a game, from `status`. Needed only when several run |
| `scene` | `start`: a path with `res://` or `uid://`. Default: the main scene |
| `headless` | `start`: no window, no picture and no sound |
| `in_front` | `start`: the window comes to the front, with sound. Default: minimised, without the focus, silent |
| `args` | `start`: up to 64 arguments for the game, which it reads with `OS.get_cmdline_user_args()` |
| `frames` | `step`: physics frames to run, 1 to 600. Default 1 |

- `start` waits up to 50 seconds for the game to answer.
- `stop` asks the game to quit. If a game that this server started has not ended after 5 seconds, the server ends it by
  force. Any other game is only asked.
- `pause` keeps the pause that the game set itself, and `resume` takes back only the agent's. Nodes whose process mode is
  "always" go on.
- `step` runs exactly as many physics frames as you ask, then the game is paused again. A `pause` during a step ends it.
- `status` also lists the last five games that ended in the last day.

| State | Meaning | What answers |
|---|---|---|
| `running`, `paused` | The main thread answers | Every tool |
| `not_answering` | The main thread gave no answer in 2 seconds: it hangs or loads | `status`, `logs`, `stop` |
| `stopped_at_error` | A debugger holds the game at a script error | `status`, `logs` |
| `ended` | The game is gone | `logs`, with the game's name |

## `logs`

Reads the messages of a game, also while it hangs and after it ended.

| Parameter | Meaning |
|---|---|
| `kinds` | Any of `error`, `warning`, `output`. Default: errors and warnings |
| `match` | Only entries with this text, in the same case |
| `after` | Only entries after this number |
| `wait_s` | Wait up to 50 seconds for a new entry |
| `game`, `cursor`, `max_chars` | As for every tool |

A running game keeps its last 2,000 messages, 1 MiB at most. One message is cut after 16 KiB, and says so. For a game that
ended, the entries come from its output file. Their numbers are those of the file, so `after` has no effect there.

## `inspect`

Reads nodes, or takes a picture. It changes nothing.

| Parameter | Meaning |
|---|---|
| `view` | `tree`, `node`, or `screenshot` where the person allowed it. Required |
| `path` | A node's path, from `/root` or from the current scene. Needed for `node`. For `tree`, where to start |
| `find` | `tree`: a name with `*` and `?`, `class:Name` or `group:name`. It looks at every depth |
| `depth` | `tree` without `find`: 1 to 32 levels. Default 3 |
| `properties` | `node`: up to 64 names, also `position:x`. Default: what differs from the class, and the script's variables |
| `max_side` | `screenshot`: the longest side, 64 to 2048 pixels. Default 1024 |
| `game`, `cursor`, `max_chars` | As for every tool |

One answer has at most 50,000 nodes, and says when it leaves some out. A string is cut after 400 characters. A picture is a
PNG file, or WebP where that would be larger than 2 MiB. In the Compatibility renderer the game stops for a moment while it
gives the picture, and the answer says for how long.

## `guide`

Gives a page of the skill, or this one. `topic` is `start`, `connect`, `logs`, `inspect`, `picture`, `pages`, `privacy`,
`faults` or `reference`.

## Sizes

| Limit | Value |
|---|---|
| One answer | 8,000 characters, or `max_chars` from 500 to 40,000 |
| A copy for further pages (`cursor`) | 60 seconds after its last use |
| Calls at the same time | 8 |

## Privacy and safety

- The link is off until somebody starts the game with `GUBBINS_PITWALL` in its environment. The server does this for its own
  games. For a game that you start yourself, set it to `1`. No project setting and no script can open the link.
- A release library of the addon has no link, so nobody can open an exported release through it.
- The link is a local pipe or socket that only your own user can open, and each game has a key of its own. Nothing goes over
  the network.
- Paths outside the project, names of the person and the computer, addresses, keys and passwords are taken out of each text
  before it leaves the game. This looks for known forms, so it cannot find everything. A picture is not checked.
- A game that the server started ends with the server, also when the server is ended by force.

## What it cannot do

- It cannot say in which line a game hangs.
- It names the functions of the engine in a crash only when that build of Godot has its symbols.
- It cannot read a game that was started without the link.
