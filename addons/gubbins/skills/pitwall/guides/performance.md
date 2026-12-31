# Find what makes the game slow or fills its memory

The tool `performance` lets the rules of Redline judge the running game. Start with `findings`:

```console
> performance {"action": "findings"}
```

The first call starts the diagnosis, waits 10 seconds and lists what the rules found, the costliest first. The diagnosis then goes
on for two minutes, and each further call without `run_s` gives it two minutes again.

- `wait_s` waits longer before the answer. Lost nodes and objects need about 40 seconds, and other memory that grows needs 100.
  A call waits at most 50 seconds, so call again.
- `run_s` sets how long the diagnosis goes on from now, up to an hour. `0` stops it.
- Do in the game what is slow, while the diagnosis runs. It judges only what happens in that time.

## Get the text for one finding

`prompt` gives the whole task that the tool itself suggests: what was measured, the likely causes, the fixes with their trade-offs
and how to verify the fix. The user gets the same text from the button **Copy prompt for an agent**.

```console
> performance {"action": "prompt", "finding": "CPU-NODES-001"}
```

- `finding` is the id of a rule or the number of a finding. A rule names its standing finding. If several findings of
  a rule ended, the answer lists their numbers, and you give one of them.
- `rewrite` gives the task to rewrite the slow code of the finding, where the list says `Rewrite advice: ready`. That needs
  cost scopes in the game's scripts.
- The text is a suggestion. Measure the finding yourself before you change something, and again after the change.

## When the list is empty

An empty list does not say that all is well. Read the lines below it:

- **These rules need more time:** call again with `wait_s`.
- **These rules read a figure that has no value:** a game without a window has no graphics time. Start the game without `headless`.
- **These rules do not apply, or are off:** they never answer in this game.
- **The game was paused:** a paused game does less work. Resume it and call again.
- **The game has fixed time:** its frame rate is not the real one. Start it without `fixed_time`.

The last 20 findings that ended stay in the list, and the first line says how many older ones are gone.
