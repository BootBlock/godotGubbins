# Catch a hitch while somebody plays

A hitch is one frame that takes much longer than the others. The hitch recorder keeps the frames around it, and says what took the
time. It runs while Redline's panel or overlay is open:

```gdscript
var overlay := GubbinsOverlay.new()
layer.add_child(overlay) # a CanvasLayer
GubbinsHitchRecorder.get_shared().hitch_recorded.connect(func(hitch: GubbinsHitch) -> void:
	print(hitch.get_frame_ms(), " ms, ", hitch.get_largest_part(), ", ", hitch.get_top_scopes(), hitch.get_counter_changes()))
```

It judges no frame before it has seen 120. If the counter `compiles_draw` changed, the engine made a pipeline while the player waited.
If the largest part is `wait`, the time is not in `_process`, `_physics_process` or the draw. Look at what runs on an input, such as
`_unhandled_input`, and at loads that hold the main thread.

To be told of long frames without a script in the game, set a watch on `long_frame` with the tool `figures` of the skill `pitwall`. With
`long_frames`, a watch on anything else records them too. The guide `moment` there tells how to see what else happened around one.

To find a stutter in a scene that you can start yourself, [record it](record.md).
