# Change a value in the running game, and measure what it costs

The tool `experiment` gives the running game other values for a while, without a restart. It can also measure what they cost. Then
the game gets its own values back. No file changes: put what you keep into the project yourself.

Your tools have no `experiment`? Then the user has not allowed changes. Ask them to add `--allow-change` to the server's command.

## Measure a change

`{"action": "try", "changes": [{"path": "World/Sun", "property": "shadow_enabled", "value": false}]}`

The game gets your value and its own in turns, seven times each. So heat, another program and a scene that moves reach both sides alike.
This takes about 9 seconds at 60 frames a second, and the first 2 are only for the load of other programs. The answer gives the cost in milliseconds a frame, for the graphics card and
for the main thread, with the range in which the true cost lies.

- **No clear difference** does not mean that the change costs nothing. The answer says how large a cost it cannot exclude.
- `not measured` is not 0. Without a window there is no time of the graphics card, so start the game without `headless`. A game that
  reads its own picture in each frame has none either, because Godot then no longer renews that time.
- In the Compatibility renderer, the time of the graphics card also holds waits for the processor. They hide small costs, and the
  answer says how large such a cost can be. To see it, use Forward+ or Mobile, or make the work larger.
- The user sees a still picture with the time that is left, because the game would flicker. The game goes on behind it, and still
  takes input.
- Vertical sync and the frame cap are off during the measurement.
- For a steady result, hold the game first with `session` and `pause`. Its scripts then do not run, so read only the time of the
  graphics card.
- Each time, the change is compared with the game's own values before and after it. A turn has 10 frames that do not count and 20
  that do. If the renderer compiles a shader in a turn, the turn is repeated. The range is the 95 % interval.
- After 300 seconds a measurement ends without a result. While a headset shows the game, only `"measure": false` is possible.
- If another session measures on the same computer, wait for it. The answer says how much other programs used
  the graphics card in the meantime, and whether the card was too busy for exact times. Then measure again on a quiet card. Only
  Windows can say it.

## Keep a change for a look

With `"measure": false`, the values stay for `keep_s` seconds: 30 if you do not say it, and at most 300. Take a picture, or read
`figures`, in that time. `{"action": "undo"}` gives the game its own values at once.

```console
> session {"action": "start", "scene": "res://samples/harbour/harbour.tscn", "headless": true}
[...]
> experiment {"action": "try", "changes": [{"path": "Boats/Ferry", "property": "scale", "value": [2, 2]}], "measure": false}
harbour-4f2a: running, process frame 19. 1 value is changed by an experiment, 30 s left.
The game has the changed values. It gets its own back in 30 s.
Changes:
  /root/Harbour/Boats/Ferry:scale: (1.0, 1.0) -> (2.0, 2.0)
> experiment {"action": "undo"}
harbour-4f2a: running, process frame 35.
The experiment is over, and each value is back.
You ended it.
Changes:
  /root/Harbour/Boats/Ferry:scale: (1.0, 1.0) -> (2.0, 2.0)
Only values went back. What the game did because of them (a sound, a hit, a save) stays.
> session {"action": "stop"}
[...]
```

## Find what each visual effect costs

`{"action": "effects"}` turns each visual effect off that is on in the main view, one after the other, in turns with the game as it is.
The answer names the cost of each, the most expensive first, and of all together. The single costs do not add up to that.

- With ten effects at 60 frames a second this takes about 2 minutes. Wait with `status` and `wait_s`. For less, name some: `"effects": ["ssao", "glow"]`.
- The ids: `ssao`, `ssil`, `ssr`, `sdfgi`, `voxel_gi`, `glow`, `fog`, `volumetric_fog`, `depth_of_field`, `sun_shadows`, `lamp_shadows`, `msaa`,
  `taa`, `screen_aa`, `upscaling`, `subsurface_scattering`, `decals`, `reflection_probes`, `particles`, `compositor`.
- Add a part of your own: `"rows": [{"name": "Grass", "path": "World/Grass", "property": "visible", "off": false}]`, up to 16.
- A game that you started stands still meanwhile, and so do its particles. Another game goes on, unless the user gave `--allow-hold`.
- An effect that the game switches itself has no cost in the answer, but the reason.

## Name a value

| What | How |
|---|---|
| A property of a node | `{"path": "Player", "property": "speed", "value": 3.5}` |
| One part of it | `"property": "position:x"` |
| A property of a resource that the node holds | `"property": "environment:glow_enabled"` |
| A parameter of a material's shader | `"property": "material_override:shader_parameter/strength"` |
| A parameter of one instance | `"property": "instance_shader_parameters/strength"` |
| A global shader parameter | `{"global": "wind", "value": [0, 1], "back": [1, 0]}` |
| Another resource | `"value": "res://fog/thin.tres"`, of the same class as now |

- A vector is `[x, y, z]`. A colour is `"#rrggbb"`, or numbers from 0 to 1.
- Up to 16 `changes` go in together and are measured as one. No two of them may touch the same value.
- A resource that several nodes share changes for all of them.
- **Global parameters:** Godot lets nobody read one in a running game. So give `back`, the value for the end. Nobody can check it.

## If the game writes the value itself

Weather, fog and exposure often change in each frame. Then the answer says `Not measured: the game writes …`. With `"hold": true`,
your value is written again before each frame is drawn. At the end, the game gets the last value that it wrote.

## What goes back, and what does not

All values go back when the time is over, after `undo`, when you or the server end, when the user clicks the line in Redline's panel, and as the
game quits. If the game wrote a value of its own in between, it keeps that one. The answer names each value that did not simply go back.

Only values go back. An enemy that died, a sound that played and a file that the game saved stay as they are. So use a saved game that is
made for tests, and never the user's own.

In a game that is connected to other computers, a changed value may go to them. Pitwall refuses it. Ask the user before you give
`"allow_connected": true`.

While a value is changed, the first line of every answer says so, and Redline's rules judge nothing. Only one experiment runs in a game
at a time, for all agents. `{"action": "status", "wait_s": 20}` waits for its end.
