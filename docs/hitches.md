# Hitches: the frames that take much longer

The hitch recorder keeps each hitch with the frames around it, and says what took the time. It is a part of
[Capture](capture.md). Stability: **experimental** (its API may change before 1.0).

## Record hitches

The hitch recorder catches the frames around a spike as they happen, so a hitch can be studied
after it has passed. It runs only while held, and Redline's panel and overlay hold the game's one
(`GubbinsHitchRecorder.get_shared()`) while they are open, where the Project Setting
`gubbins/capture/hitches` is on (the default): with both closed, the setting off or Capture off, it
holds nothing and does nothing. While held it holds the cost scopes' recording, the sampler and the
counters' probes, as a capture does.

```gdscript
var recorder := GubbinsHitchRecorder.get_shared()
var writer := GubbinsCaptureWriter.new()
recorder.hitch_recorded.connect(func(hitch: GubbinsHitch) -> void:
	print(hitch.get_frame_ms(), " ms in ", hitch.get_scene_path(), ": ", hitch.get_top_scopes())
	writer.write_hitch(hitch))
```

## What is a hitch

A frame is a hitch when its frame time (from one process mark to the next) is more
than both `gubbins/capture/hitch_factor` times the median frame time (2.5 by default) and the median
plus `gubbins/capture/hitch_min_ms` (8 ms), so neither a slow game's frame at twice its median nor a
fast game's jump of a few milliseconds is one. The median is the rolling median of the 120 frames
before the frame judged (two seconds at 60 frames a second), within one histogram bin (0.05 ms below
100 ms) of the exact figure, and a hitch frame joins it as any frame does. No frame is judged until
those 120 frames are recorded (the warm-up, `is_warmed_up()`), each time the recorder is held
afresh. While an agent watches long frames with a limit of its own (`over_ms`, see [Pitwall](pitwall.md)),
a frame of that length or longer is a hitch too, also in the warm-up. A run of consecutive hitch frames is one hitch; its peak is the run's longest frame.

## The frames that it keeps

Every frame recorded goes into a pre-roll sized once: the newest
`gubbins/capture/hitch_pre_roll` frames (120), each with what a capture keeps (its parts, the 13
counters and its scope spans). A hitch keeps, as one capture record, the pre-roll's frames before it,
its run and the `gubbins/capture/hitch_post_roll` frames after it (30), and is
recorded (`hitch_recorded(hitch)`, after the frame that ends it) once its post-roll has passed. The
record has room for a run of 60 frames. A longer run takes the room that the other two parts leave, and
the hitch is recorded when the record is full. A
hitch frame in a post-roll ends it there and opens the next hitch. Of
`gubbins/capture/hitch_max_spans` spans a hitch keeps (8,192), at most half go to its pre-roll (the
newest frames whose spans fit; older ones are left out), and the rest to its run and post-roll; a
frame's spans past the pre-roll's half are dropped (the frame kept), and a frame whose spans pass the
hitch's room ends the hitch before it (`get_dropped_spans()` counts what was dropped). When the last
board closes, a hitch still open is recorded with the frames it has. The recorder
keeps the last `gubbins/capture/hitch_keep` hitches (16), the oldest replaced; their storage is made
at the first hold and reused, unless a `GubbinsHitch` your code still holds keeps a hitch's frames:
the slot then takes a spare record, never made in a frame's recording. Spares are made when hitches
are handed to your code (in the announcement or `get_hitches()`), one for each of the next two slots
to open whose hitch your code holds (at most two: no hitch can open in a slot further on before the
next announcement), and let go of at the next announcement or `get_hitches()` once no longer
needed. `get_hitches()` lists the hitches, oldest first, and `clear()` forgets them; they stay
readable after the boards close. Changing a hitch setting takes effect at the next hold, and forgets
the hitches kept.

## What a hitch says

The class has these (`GubbinsHitch`, and `to_dictionary()`):

| Getter | What it is |
|---|---|
| `get_frame()` | The sampler's count of frames timed at its peak frame. |
| `get_first_frame()` | The same count at its run's first frame, the frame first judged a hitch. A post-roll cut short by the next hitch ends at that hitch's first frame. |
| `get_time_s()` | Its peak frame's start, in seconds from the engine's start. |
| `get_frame_ms()`, `get_work_ms()` | Its peak frame's time and work. |
| `get_median_frame_ms()`, `get_median_work_ms()` | The medians its first frame was judged against. |
| `get_largest_part()` | Its peak frame's largest part: `physics`, `process`, `draw`, or `wait` (the frame past its work). |
| `get_top_scopes()` | Its peak frame's five costliest scopes: `name`, `ms` (every thread together) and `calls`. |
| `get_counter_changes()` | The counters that changed over it (from the frame before its run to its run's last frame), the pipeline compiles first: `id`, `before`, `after`. |
| `get_scene_path()` | The `res://` path of the scene that was current as it began. |
| `get_pre_roll_frames()`, `get_run_frames()`, `get_post_roll_frames()`, `get_frame_count()` | Its frames. |
| `get_dropped_spans()` | Spans of its run and post-roll not kept. |

## On the graphs

Each board's graphs mark every hitch kept at its peak frame, with a line in the
palette's `bad` colour behind the series. A hitch has its mark at once, before its post-roll ends. The marks are a row of the graph's own samples, written as
the graph draws at its rate, so they cost no draw call and no work between draws. In the panel, the
tooltip over a marker names the hitch's frame time against the median, its largest part and its
costliest scope.
