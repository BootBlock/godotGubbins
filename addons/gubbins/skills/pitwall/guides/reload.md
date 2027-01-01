# Load a changed script or shader in the running game

The tool `experiment` also loads new code, without a restart. It needs `--allow-change`, as all of that tool does.

Save the file first. Then `{"action": "reload", "files": ["res://player.gd"], "measure": false}` gives the running game its new code for
`keep_s` seconds, and then the old code again. Objects keep their values. Without `"measure": false`, both codes run in turns and the
answer gives the cost of the new one.

- Name all files that changed together, up to 16. All load, or none does. Scripts that extend one of them load again by themselves.
- Code with an error never reaches the game. The answer has the error and its line. A game without a window compiles no shader, so
  start it with a window to see the errors of one.
- It takes `.gd`, `.gdshader` and `.gdshaderinc`. For C#, a compute shader or another base class, start the game again.
- `_ready` and `_init` do not run again. Other scripts keep the old values of constants from a changed file until you name them too.
- At the end, the file still has the new code. Only the running game gets the old one.

## If something would be lost

If a reload would lose something for ever, nothing changes, and the answer says what it is. Start the game again, or give its name in `accept`:

| Name | What is lost |
|---|---|
| `awaits` | A function that waits in an `await` stops for ever |
| `lambdas` | A lambda on a signal goes silent, because its function changed |
| `variables` | New variables begin empty. Lost ones do not come back |
| `threads` | Nothing for sure. The game can crash if a thread runs the old code at that moment |
| `undo` | The way back: the old code does not fit the files on the disk, so the new code stays |
| `debugger` | Nothing. But an error stops the game in the editor until the user lets it go on |

With `accept`, only `"measure": false` is possible.
