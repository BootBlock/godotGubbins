# What Pitwall hides, and what it does not let you do

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
harbour-4f2a: running, process frame 47. Scene res://samples/harbour/harbour.tscn (Harbour). 2 errors, 0 warnings. Started 0 s ago by this server.
  No window. View: 1152 x 648 pixels, the project's size.
> inspect {"view": "node", "path": "/root/Harbour", "properties": ["harbour_master"]}
harbour-4f2a: running, process frame 29.
/root/Harbour (Node2D), 4 children
Script: res://samples/harbour/harbour.gd
Scene: res://samples/harbour/harbour.tscn
Properties:
  harbour_master = {"name": "Ada", "password": <secret>}
> session {"action": "stop"}
harbour-4f2a: ended, exit code 0. To read its logs, pass this id as `game`.
```

## Hidden text

Pitwall removes these from the game's text before you see it:

- **What follows a name such as password, token, secret or API key.** A node shows `<secret>` as the value. In a log, the rest
  of the message goes too, because nobody can say for sure where the value ends. You then see `[hidden: the rest of this
  entry after the word token]`. The next messages are complete.
- **Keys and passwords without a name:** private keys, long random keys, and the password in a web address. You see `<token>`.
- **What a user typed into a password field.**
- **Who and where:** `<user>`, `<host>`, `<email>`, `<ip address>`, and `<outside project>` for a path outside the project. Paths
  inside it begin with `res://` or `user://`.

You cannot switch this off. If you need such a value, ask the user.

After a game has ended, its log file does not show where a message ends. All output between a secret and the next error of the
engine is then hidden. To see it, read the logs while the game runs. A value that contains such an error can end that part too early.

This cannot find everything: no list of names is complete, and pictures are not checked at all. Tell the user to read a log or
look at a picture before they share it.

## Permissions

The user gives permissions in the server's command. You cannot give them to yourself.

| Argument | What it allows |
|---|---|
| none | Read every game of this project that has a link. Start games, and pause, step, stop and play those |
| `--allow-picture` | Pictures of the game |
| `--allow-change` | Change values of a running game for a while, with the tool `experiment` |
| `--change-minutes <n>` | Set the longest time of one change: 1 to 1440 minutes, 30 without it. You can only ask for less |
| `--allow-hold` | Pause, step, stop and play a game that the user started |
| `--read-only` | Reading only |

After `not_allowed`, do not try to work around it. Do what you can without the permission, or tell the user which argument you
need and why.

No permission shows a private value. `watch` and `experiment` refuse a property with a private name, such as `password`, with `not_allowed`.
