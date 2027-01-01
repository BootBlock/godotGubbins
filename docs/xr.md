# XR: a headset's frames, its session and its budget

XR measures a game that runs on an OpenXR headset: how long each frame waits for the runtime, how
long the render thread takes to submit it, how far ahead the runtime predicts it is shown, and which
frames came late. While a session runs, the headset's refresh interval is the frame's budget and its
cap, in place of the desktop's. A figure that the runtime does not give says why; it is never a
guess. Stability: **experimental** (its API may change before 1.0). **It has not yet run with a
headset**: see [The proofs](proofs.md#xr).

| Question | Section |
|---|---|
| How do I turn it on? | [Turn it on](#turn-it-on) |
| Which figures are there? | [The figures](#the-figures) |
| Which budget is in force? | [The budget and the cap](#the-budget-and-the-cap) |
| What if nobody wears the headset? | [A session without focus](#a-session-without-focus) |
| How do I change the refresh rate or the foveation? | [The session and the foveation](#the-session-and-the-foveation) |
| The engine prints a warning. | [A warning from the engine](#a-warning-from-the-engine) |
| What does it cost the game? | [Its cost](#its-cost) |
| How do I test it with a headset? | [The experiments](#the-experiments) |

## Turn it on

1. Set the Project Setting `gubbins/xr/enabled` to on. It is off by default.
2. Make sure that `xr/openxr/enabled` is on.
3. Restart the game.

The engine takes an OpenXR wrapper only before it starts OpenXR, so the library must then load at the
engine's core level. In every other project, and always in the editor, the library loads at the scene
level, and the editor can reload it without a restart. The editor measures no headset: by default the
engine does not start OpenXR there.

With `gubbins/xr/enabled` off, no wrapper is registered and nothing is measured: only the classes'
and the figures' names exist, and each figure says why it has no value. With
`gubbins/modules/xr/enabled` off (or `GUBBINS_MODULE_XR=OFF` at build time) the figures do not
resolve either, and a layout or a rule that names one leaves it out quietly
(`GubbinsFigures.get_missing_module`).

If you start the game with `--xr-mode on` while `xr/openxr/enabled` is off, OpenXR starts without the
wrapper, and the figures say that OpenXR is off in the project.

## The figures

Each is over the last second, from the frames that had the player's focus, except three. `xr.refresh` and
`xr.interval` are of the session now, and have a value also while nothing holds a figure.
`xr.should_render` is of the newest frame.

| Figure | What it is |
|---|---|
| `xr.wait` | The main thread's mean wait for the runtime (`xrWaitFrame`), in milliseconds. It includes the engine's short update of the head's pose. |
| `xr.render_submit` | The render thread's mean time from just after `xrBeginFrame` to just before `xrEndFrame`, in milliseconds. A frame with nothing to show has none. |
| `xr.period` | The mean period that the runtime predicts between two frames, in milliseconds. It may be longer than the refresh interval, for example while the runtime holds the game to half rate. |
| `xr.refresh` | The refresh rate that the runtime reports, in hertz. |
| `xr.interval` | The refresh interval, in milliseconds: from `xr.refresh`, or, where the runtime reports no rate, the shortest period it predicted in the session. |
| `xr.lead` | The mean time from the runtime's release of a frame to the moment it predicts the frame is shown, in milliseconds. |
| `xr.late_frames` | The frames that came at least one refresh late. |
| `xr.late_refreshes` | The refreshes that had no new frame. |
| `xr.should_render` | 1 where the runtime asks the game to draw, else 0. |

A frame is late when its predicted display time is more than one and a half intervals after that of
the frame before it. This is read from the runtime's predictions; it is not the compositor's own
count. The engine gives an extension no call before `xrBeginFrame` or after `xrEndFrame`, so the
time of those two calls themselves is not in any figure.

`GubbinsXR` answers from any script: `get_ids()`, `get_value(id)` (NAN where it has none),
`is_available(id)`, `get_reason_code(id)` (one of the `REASON_*` constants) and `get_reason(id)`.
`is_measuring()` says whether this run measures a headset, and `is_recording()` whether a board or a
rule holds a figure now.

| Reason | When |
|---|---|
| `REASON_MODULE_OFF` | The module is switched off. |
| `REASON_MEASURE_OFF` | `gubbins/xr/enabled` was off as the game started. |
| `REASON_IN_EDITOR` | This is the editor. |
| `REASON_OPENXR_OFF` | `xr/openxr/enabled` is off. |
| `REASON_NO_SESSION` | No OpenXR session runs. |
| `REASON_NOT_FOCUSED` | The session does not have the player's focus. |
| `REASON_NOT_READ_YET` | No frame with focus was read in the last second (none is read while nothing holds a figure), or the interval is not known yet. |
| `REASON_NO_REFRESH_RATE` | The runtime does not offer `XR_FB_display_refresh_rate`. |
| `REASON_NO_CLOCK` | The runtime does not offer the time conversion that `xr.lead` needs. |
| `REASON_NOTHING_SUBMITTED` | No frame in the last second had something to show. |

## The budget and the cap

While a session runs, `GubbinsHost.budget("frame_ms", …)` and `frame_cap_ms()` give the headset's
interval, and "Bound by" names the headset as what holds the frame. Where `Engine.max_fps` holds the
game to a longer frame, the cap and its name are those of the frame cap. The budget of `fps` follows
the headset's interval. Where the headset's interval is shorter than the project's `frame_ms`, each
part of the frame (`gpu_ms`, `work_ms` and the others) keeps its share of the frame. A game's own
`_budget`, `_frame_cap_ms` and `_frame_cap_name` still win. The host emits `changed` when the
interval changes.

## A session without focus

While a dashboard is open or the headset is off the head, the game's frames say nothing about the
game. Such a frame stays in a capture and on a graph. It is left out of the sampler's statistics, of
"Bound by" and of a benchmark's run. The live figures and the table of the GPU passes leave it out. A
GPU pass run leaves it out too, warm-up included. Such a run, and a benchmark's, waits until the
headset is in use again, and ends with what it has after a minute without a break.
The hitch recorder judges no hitch by it, and no headset figure counts it. Diagnose neither raises nor resolves a finding,
and a rule whose trigger must hold for some seconds counts them afresh when the headset is in use again.

## The session and the foveation

`GubbinsXR.get_session()` gives the runtime and its version, the headset, the session's state, the
refresh rate and those on offer, the render target's size and multiplier, the blend mode, the
foveation settings and, where the main window draws the headset, its 3D scale, MSAA and `vrs_mode`.
It is empty while no session runs. The runtime, the headset and its rate also stand in the environment
of a capture, of a GPU pass result and of an evidence bundle, so that runs on two runtimes are not
compared by mistake.

`GubbinsXR.get_foveation()` says what Godot 4.8 makes of the foveation the project asks for, and
`get_foveation_text()` says it in words. `get_foveation()` gives one of the `FOVEATION_*`
constants: `FOVEATION_UNKNOWN` while no session runs, or where the main window does not draw the headset. The
engine reports none of this. The answers come from its source and are not yet confirmed on a headset:

- On Vulkan, no foveation applies unless the headset viewport's `vrs_mode` is `VRS_XR`.
- `xr/openxr/foveation_level` acts only where the runtime offers `XR_FB_foveation`. Elsewhere
  `VRS_XR` uses Godot's own pattern, and the level does nothing.
- On Direct3D 12 and Metal the engine does not ask the runtime for foveation. Only Godot's own pattern applies.
- Compatibility takes the runtime's foveation without `vrs_mode`, and has no pattern of its own. It takes
  it with the `opengl3` driver only, not with OpenGL ES or ANGLE.
- Forward+ does not take the runtime's density map, so the runtime's foveation may not apply there.

## A warning from the engine

The first time a headset frame is read, Godot 4.8 prints "OpenXR: Next frame timing called, verify this
is intended." once. XR causes it: `xr.period`, and the interval where the runtime reports no refresh
rate, come from that call, and the engine offers no other. The warning does not mean that your game has
a fault. The engine prints it once in each run, so it does not appear again if your own code makes the
same call.

## Its cost

Not yet measured. While no reader holds a headset figure, each hook of the frame ends at one test.
One case reads more: where the runtime reports no refresh rate, the first 120 focused frames are read
to find the interval. While a figure is held, a frame adds clock reads on the main and the render
thread, one call to the render thread and one entry in a ring of a fixed size.

## The experiments

`spikes/xr/` holds experiments that are never built with the suite or shipped. Its
[README](../spikes/xr/README.md) says how to run them and what each has shown.
