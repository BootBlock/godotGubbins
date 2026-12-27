# The XR experiments

Each answers a question that decides what the XR module may use. They are built by hand, never with
the suite, and never shipped.

| Question | Experiment | Answer |
|---|---|---|
| Can an OpenXR API layer time the frame calls exactly? | `layer/` | Not known yet: the test passes over a scripted next layer, but the layer has not run beside a game. |
| Can a process of its own read SteamVR's frame timing beside an OpenXR game? | `openvr/probe.cpp` | Not known yet: it needs a headset on SteamVR. |
| Can the checks run on a runtime with no headset (Monado)? | None yet | Not known yet. |

## Build

You need CMake, a C++20 compiler, the `extern/openxr-sdk` and `extern/doctest` submodules and, for the
SteamVR probe only, a copy of the OpenVR SDK.

```sh
cmake -S spikes/xr -B <build folder> -DOPENXR_INCLUDE=<repository>/extern/openxr-sdk/include -DOPENVR_ROOT=<OpenVR SDK>
cmake --build <build folder> --config Release
ctest --test-dir <build folder> -C Release --output-on-failure
```

Leave `OPENVR_ROOT` out to build without the probe. The test plays the loader over a scripted next
layer, so it needs no loader, runtime or headset.

## Run the layer beside a game

1. Connect the headset, and start its runtime.
2. Close every terminal that has administrator rights. The OpenXR loader ignores the layer's path in
   an elevated process.
3. Run the game through the launcher:

   ```sh
   python spikes/xr/run_with_layer.py --layer <folder of gubbins_xr_layer.json> --log <file.csv> -- <game> [arguments]
   ```

4. Play for one minute, then quit the game from its own menu. The layer writes its log as the game
   ends its OpenXR instance.

The launcher prints how many frames the layer timed. Zero frames mean that the runtime or the loader
did not take the layer. Do the run once on each runtime (SteamVR, Meta Quest Link).

## Read SteamVR's frame timing

1. Start SteamVR and an OpenXR game that runs on it.
2. Put `openvr_api.dll` from the OpenVR SDK beside `openvr_probe`.
3. Run `openvr_probe 20`.

The probe prints one line a second. It never starts SteamVR: where SteamVR does not run, it says "not
available" and ends with 2.
