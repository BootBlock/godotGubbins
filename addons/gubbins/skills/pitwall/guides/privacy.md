# What Pitwall hides, and what it does not let you do

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
<record>
> inspect {"view": "node", "path": "/root/Harbour", "properties": ["harbour_master"]}
<record>
> session {"action": "stop"}
<record>
```

## Hidden text

Pitwall removes these from the game's text before you see it:

- **The value of a name such as password, token, secret or API key:** `<secret>` in a node, `<token>` in other text. In a log
  line, everything after the name goes, and the rest of the message too if a quote or a bracket is open.
- **Keys and passwords without a name:** private keys, long random keys, and the password in a web address.
- **What a user typed into a password field.**
- **Who and where:** `<user>`, `<host>`, `<email>`, `<ip address>`, and `<outside project>` for a path outside the project. Paths
  inside it begin with `res://` or `user://`.

You cannot switch this off. If you need such a value, ask the user.

This cannot find everything: no list of names is complete, and pictures are not checked at all. Tell the user to read a log or
look at a picture before they share it.

## Permissions

The user gives permissions in the server's command. You cannot give them to yourself.

| Argument | What it allows |
|---|---|
| none | Read every game of this project that has a link. Start games, and pause, step and stop those |
| `--allow-picture` | Pictures of the game |
| `--allow-hold` | Pause, step and stop a game that the user started |
| `--read-only` | Reading only |

After `not_allowed`, do not try to work around it. Do what you can without the permission, or tell the user which argument you
need and why.
