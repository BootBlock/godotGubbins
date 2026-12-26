# Move a hot path of this Godot project to C++

## Task

godotGubbins, a performance suite that runs inside this Godot project, raised the finding **CPU-SCRIPT-001** (warning, area cpu): Scripts and nodes take longer than their budget. It then measured the hot path behind it and advises this rewrite. Move the hot path to a C++ class in a GDExtension, keep the script's public API, and show by measurement what it gained.

- Hot path: foragers.live (res://advisor/native_cpp/native_cpp.gd, lines 67 to 71)
- Advice: C++ in a GDExtension. Of its operations that were read, arithmetic is 61.5 % and branches are 30.8 %: work that GDScript interprets one step at a time.
- Strength: strong
- Confidence: 87 %
- Expected gain: Not yet measured: the calibration pairs are not timed on this platform.

The advice rests on measurements and on a reading of the script. If the code shows that the advice is wrong, stop, say why, and change nothing.

## The hot path

```gdscript
	GubbinsScope.begin(&"foragers.live")
	GubbinsScope.elements(FORAGERS)
	for forager in _foragers:
		_store += forager.live(delta)
	GubbinsScope.end_with(_store)
```

## The evidence

Bound by: Game logic: 6.0 of 9.0 ms. Cost of the finding: 2.00 ms a frame over its budget.

| Figure | Value |
|---|---|
| `hot.ms` | 6.00 ms |
| `hot.calls` | 1.0 |
| `hot.unseen` | not measured |
| `hot.unchanged` | 0.0 % |
| `hot.elements` | 2,000 |
| `hot.scaling` | not measured |
| `hot.share_of_process` | 80.0 % |

| Figure | Value |
|---|---|
| `static.untyped_in_loop` | 0 |
| `static.variant_containers` | 0 |
| `static.string_building` | 0 |
| `static.engine_calls_in_loop` | 0 |
| `static.engine_call_share` | 0.0 % |
| `static.node_lookups` | 0 |
| `static.nested_same` | 0 |
| `static.time_stepped` | 0 |
| `static.arithmetic_share` | 61.5 % |
| `static.branch_share` | 30.8 % |
| `static.cpu_reads_result` | 1 |
| `static.allocations_in_loop` | 0 |
| `static.node_per_element` | 0 |
| `static.unread_calls` | 0 |
| `static.loops` | 1 |
| `static.recursive_functions` | 0 |

| Metric | Value | How it was read |
|---|---|---|
| `process.mean` | 6.00 ms | mean of every frame in the 1 s window |
| `process.p99` | 2.00 ms | over the last 1,200 frames, at the window's end |
| `budget.process_ms` | 4.00 ms | the game's budget |
| `nodes_processing` | 50 | at the window's end |

- Engine: Godot 4.8.0 (stable)
- Renderer: forward_plus
- Platform: Windows, x86_64
- Processor: AMD, 16 logical cores
- Graphics: NVIDIA, discrete
- Memory: 32 GiB class

- Scene: `res://advisor/native_cpp/native_cpp.tscn`
- Node: `/root/NativeCpp`

The developer will attach the evidence bundle `CPU-SCRIPT-001-20261218-120000.json` (JSON, with the frame times beside it as CSV of the same name).

Where the evidence comes from:

- Figures given for foragers.live, not measured by the advisor.
- A reading of res://advisor/native_cpp/native_cpp.gd, lines 67 to 71, and of the functions of that script that they call, less the cost scopes inside it.
- Nothing proves that the work can leave the main thread. The proof stops at line 70.
- The editor's script profiler is not reachable from an editor plugin in Godot 4.8, so this advice does not use it.

## Why not another rewrite

- Share the loop among worker threads: Nothing proves that its turns can run in any order, or there are too few of them to share.
- A compute shader: Nothing proves that its turns can run in any order and that only the drawing gets the result, or there are too few of them.
- A vertex shader: Nothing proves that each value comes only from the instance's number and from values that all share, or there are too few instances.
- A fragment shader: Nothing proves that it fills a whole image that is only drawn, each pixel by itself, or the image is too small.

## What this rewrite costs

1. Move the hot path alone into a class of a GDExtension, with the same methods and signals. Trade-off: The project needs a compiler, godot-cpp for the engine's version, and a build for each platform and architecture.
2. Give the data to C++ in packed arrays, in one call for the whole loop. Trade-off: A call for each element costs as much as it saves.
3. Keep the script version, and compare the two on the same inputs. Trade-off: Two versions must be changed together until the old one goes.
4. Build a debug and a release library, and put both in the .gdextension file. Trade-off: A fault in C++ can end the game, and a debugger for C++ is needed to find it.
5. For the web, build with threads and with dynamic linking as the export template needs. Trade-off: The web export needs a template that is built with extension support.

## 1. Measure first

Do this before you change any code.

1. Run the scene above with godotGubbins' Capture and Diagnose modules on (the Project Settings `gubbins/modules/capture/enabled` and `gubbins/modules/diagnose/enabled`).
2. Record a capture of the hot path at work: `GubbinsCapture.start()`, the same actions for the same time, `stop()`, then `GubbinsCaptureWriter.write(capture)`.
3. Write down the time and the calls a frame of the hot path's scope. Keep the capture: the last step repeats it.

If the hot path is in no `GubbinsScope`, put one around it first, and keep it in the new code under the same name.

## 2. Do less work first

Do these steps in this order, before the rewrite. Measure again after each one. If the finding is gone, stop there and report it: the rewrite is then not needed. If no step is listed, go on.

## 3. Set up godot-cpp

If the project already has a GDExtension built on godot-cpp, add the class to it. If not:

1. Add godot-cpp as a Git submodule. Pin it to a commit that carries the API file of the engine version above, and set `GODOTCPP_API_VERSION` to that version (such as `4.8`). For a changed engine build, dump the API with `godot --headless --dump-extension-api`, and point `GODOTCPP_CUSTOM_API_FILE` at it.
2. Write a CMake project with one `SHARED` library that adds godot-cpp with `add_subdirectory` and links `godot::cpp`. Use C++20 and strict warnings for your own code, not for godot-cpp. A build profile (`GODOTCPP_BUILD_PROFILE`) that lists only the engine classes you name makes the build short. Include `OS` in it: godot-cpp's own code uses it.
3. Write `register_types.cpp`: an `extern "C"` entry function that makes a `GDExtensionBinding::InitObject`, and an initialiser that registers the class with `GDREGISTER_CLASS` at the scene level.
4. Write the `.gdextension` file: `entry_symbol` (the entry function's name), `compatibility_minimum` (the engine version above, major and minor), and one line in `[libraries]` for each platform and build, such as `windows.debug.x86_64` and `linux.release.x86_64`.

`project/calibration/native/` in the [godotGubbins repository](https://github.com/BootBlock/godotGubbins) is a small, complete project of this kind.

## 4. Write the class

- **Binding.** Derive from the script's base class with `GDCLASS`. Bind each public method, property and signal in `_bind_methods` (`ClassDB::bind_method`, `ADD_PROPERTY`, `ADD_SIGNAL`) under the names and types that the script has.
- **The loop.** Pass whole packed arrays in one call, not one call for each element. Read them through `ptr()` and write them through `ptrw()`, taken once before the loop. Keep `Variant`, `Dictionary`, `String` and engine calls out of the loop. Make each `StringName` once.
- **Ownership.** Hold a `RefCounted` or a `Resource` in a `Ref<>`, and make it with `instantiate()`. Make a node with `memnew`: its parent frees it, or call `queue_free()`. Hold a node that you do not own by its `ObjectID`, and look it up before use. Never use `delete` on an engine object.
- **Threads.** Work on plain data in a worker (`WorkerThreadPool`). Touch the scene tree, and most engine objects, on the main thread only.
- **Scope.** Keep the scope's name with godotGubbins' header `addons/gubbins/include/gubbins_scope.hpp`, so that the two versions are measured alike.

Documentation: [Using GDExtension with C++](https://docs.godotengine.org/en/stable/tutorials/scripting/cpp/index.html), [Thread-safe APIs](https://docs.godotengine.org/en/stable/tutorials/performance/thread_safe_apis.html).

## 5. Keep the public API

Code, scenes and saved data outside this script rely on it. Keep every name, type, default value, signal and exported property:

```gdscript
var hungry: bool
func add_camera(at: Vector3, target: Vector3) -> Camera3D
func hold_frame_rate(frames_per_second: int) -> void
func interpolate_physics(on: bool) -> void
func cause_each(per_second: float, cause: Callable) -> void
func budget(figure: StringName, fallback: float) -> float
```

## 6. Check that it behaves the same

Run the GDScript class and the C++ class on the same fixed inputs, with fresh inputs for each. Compare whole numbers and text exactly, and floats within a few units in the last place. Test no element, one element and many elements. Seed any random numbers alike.

## 7. Build, export and keep a way back

1. Build `template_debug` and `template_release` for each platform that the game ships on. The editor and a debug export load the debug library; a release export loads the release library.
2. Export the game for each platform and run it: a library that is missing for a platform shows only there. A web export needs an export template built with dynamic linking.
3. Keep the GDScript class until the C++ class passes the parity test on every platform. Choose between the two in one place, so that one changed line goes back to GDScript, and use GDScript where the library is not loaded.

## 8. Measure again

Repeat the capture of step 1: the same scene, actions, settings, machine and kind of build. Report the scope's time and calls a frame before and after, side by side.

Once the finding resolves, the suite marks it verified when this has held for its sustain window (its own `for`, else the rule's):

```
process.mean <= budget.process_ms * 0.9 for 5s
```

## The before-and-after report

There is no baseline of this scene. Before you change anything, write a benchmark of it (a `GubbinsBenchmark` resource) and save a baseline:

`godot --path . --script res://addons/gubbins/benchmark/run.gd -- --benchmark=<path> --save-baseline=<name>`

After the change, run that benchmark again the same way with `--baseline=<name>` in place of `--save-baseline`, and give the table it prints. Say so where it shows no significant change.

## Constraints

- State no gain that you did not measure.
- Change only this hot path and what calls it. Report anything else you notice rather than changing it.
- Measure a release build of the library: a debug build is much slower.

## Definition of done

- The C++ class is in use through the same API, and one line goes back to GDScript.
- The parity test passes on each platform that you could run. The others are named.
- The build steps are written down in the project.
- The numbers before and after are reported, taken the same way.
- CPU-SCRIPT-001 is no longer raised, or is marked verified. If it still is, say what the remaining cost is.
