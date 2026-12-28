# What Pitwall hides, and what it does not let you do

## Hidden text

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
<record>
> inspect {"view": "node", "path": "Harbour", "properties": ["harbour_master"]}
<record>
> session {"action": "stop"}
<record>
```

Each text of the game loses its private parts before it reaches you:

- Paths outside the project, the names of the person and the computer, e-mail addresses, IP addresses, and long random
  keys.
- The value of anything whose name says password, token, secret or key.
- What a person typed into a field that hides its text.

Paths in the project begin with `res://`. The first line says how many places were rewritten. You cannot switch this off. If
you need such a value, ask the person. A picture is not checked in this way, so it needs a right of its own.

## Rights

The person gives rights in the server's command. You cannot give them to yourself.

| Argument | It allows |
|---|---|
| none | Read every game with a link. Start, pause, step and stop your own |
| `--allow-picture` | Pictures of the game |
| `--allow-hold` | Pause, step and stop a game that a person started |
| `--read-only` | Reading only. You cannot start a game |

After `not_allowed`, do not look for a way round it. Do what you can without that right, or tell the person which argument
is needed and why.

## The person at the computer

Your games start behind the person's windows, without the focus and without sound. A game can still bring its own window to
the front by script. If one does that, start it with `headless`. A game that is exported as a release has no link at all.
