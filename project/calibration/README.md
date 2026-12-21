# Calibration pairs

Each folder here holds one shape of work, written more than one way. The pairs exist so that the gain
of a rewrite can be measured on a platform. **No version is timed yet**: the only check is that the
versions agree.

| Shape | GDScript | C++ | Compute shader | Vertex shader |
| --- | --- | --- | --- | --- |
| `arithmetic_loop` | yes | yes | yes | no: it draws nothing |
| `engine_call_loop` | yes | yes | no: a shader cannot call the engine | no: a shader cannot call the engine |
| `container_churn` | yes | yes | yes | no: it draws nothing |
| `string_building` | yes | yes | no: a shader has no text | no: a shader has no text |
| `per_element_motion` | yes | yes | yes | yes |

- The GDScript versions are statically typed, so a ratio measures the port and not the typing.
- The compute shaders use 32-bit floats. `arithmetic_loop` leaves the sum to the CPU, and
  `container_churn` leaves the ordered fold to the CPU.
- The vertex shader keeps no state. It gives the motion as a function of time, so it is close to the
  stepped motion but not equal to it. An element that reaches the floor stays on it.
- `calibration_inputs.gd` holds the sizes and builds the same inputs for every version.

## The native versions

`native/` is a CMake project of its own, with its own `.gdextension`. It uses
`cmake/godot-native/GodotNative.cmake` and godot-cpp as a project outside this repository does. The
godotGubbins library does not contain it.

`native/` and `bin/` each hold a `.gdignore`, so the editor and the sample project never load this
library. `run_parity.gd` loads it by its path.

## Check that the versions agree

1. Stage the addon into the sample project ([docs/building.md](../../docs/building.md)).
2. Configure and build the native versions. On Windows, use an "x64 Native Tools" prompt. The library
   is written to `project/calibration/bin/`.

   ```
   cmake -S project/calibration/native -B <build folder> -G Ninja -DCMAKE_BUILD_TYPE=Debug -DGODOTCPP_TARGET=template_debug
   cmake --build <build folder> --parallel <jobs>
   ```

3. Import the project, which also compiles the compute shaders. Then run the check.

   ```
   godot --headless --path project --import
   godot --headless --path project --script res://calibration/run_parity.gd
   ```

The check compares each GDScript result with its native result. Whole numbers and text must be equal.
Floats must be within 4 units in the last place. The shaders are only checked for compiling. A run
with no RenderingDevice does not make the compute pipelines, and says so.
