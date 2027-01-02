cmake_minimum_required(VERSION 3.28)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" GUBBINS_VERSION LIMIT_COUNT 1)
project(godotGubbins VERSION ${GUBBINS_VERSION} LANGUAGES C CXX)

# Godot 4.8 only: the pinned godot-cpp ships the 4.8 API file, and it is the one API authority.
set(GODOTCPP_API_VERSION "4.8" CACHE STRING "Godot API the bindings are generated from" FORCE)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(godot-native/GodotNative)
include(GubbinsModules)
include(PitwallGuides)
godot_native_check_compilers()

option(GUBBINS_BUILD_TESTS "Build the native unit tests (doctest, run by CTest)" ${PROJECT_IS_TOP_LEVEL})

add_subdirectory(extern/godot-cpp SYSTEM)

# The worker readings, the cost scopes' rings and the intern table's lock are the standard library's threads.
find_package(Threads REQUIRED)

# The core's logic that needs no engine (rings, statistics, the frame split, its totals, budgets and cap, the "Bound by" verdict,
# probe counts, the module registry, bands, value text, graph scales, rate clocks, self time, quad slots, id sets,
# adapter kinds, hardware classes, a child engine's command line, the redactor, the worker reading, and the trigger
# language's compiler and evaluator with its sustain windows): one static
# library, linked into the extension and into the native tests, so both run the same code.
add_library(
    gubbins_logic STATIC
    src/core/logic/adapter_kind.h
    src/core/logic/bands.h
    src/core/logic/bound_by.cpp
    src/core/logic/bound_by.h
    src/core/logic/card_flow.h
    src/core/logic/change_journal.h
    src/core/logic/child_engine.cpp
    src/core/logic/child_engine.h
    src/core/logic/clock_format.cpp
    src/core/logic/clock_format.h
    src/core/logic/drawn_window.h
    src/core/logic/fixed_ring.h
    src/core/logic/frame_budget.h
    src/core/logic/frame_cap.h
    src/core/logic/kept_screen_rate.h
    src/core/logic/frame_split.cpp
    src/core/logic/frame_split.h
    src/core/logic/frame_totals.h
    src/core/logic/frame_state.h
    src/core/logic/gdscript_reader.cpp
    src/core/logic/gdscript_reader.h
    src/core/logic/graph_scale.cpp
    src/core/logic/graph_scale.h
    src/core/logic/hardware_class.cpp
    src/core/logic/hardware_class.h
    src/core/logic/headset_state.cpp
    src/core/logic/headset_state.h
    src/core/logic/id_set.h
    src/core/logic/keyed_lines.cpp
    src/core/logic/keyed_lines.h
    src/core/logic/letters.h
    src/core/logic/listener_list.h
    src/core/logic/log_kind.h
    src/core/logic/measured_frame.h
    src/core/logic/memory_reading.cpp
    src/core/logic/memory_reading.h
    src/core/logic/module_registry.cpp
    src/core/logic/module_registry.h
    src/core/logic/pace.h
    src/core/logic/part_figures.h
    src/core/logic/probe_counts.h
    src/core/logic/quad_layers.h
    src/core/logic/quad_slots.h
    src/core/logic/rank_statistics.cpp
    src/core/logic/rank_statistics.h
    src/core/logic/rate_clock.h
    src/core/logic/recent_map.h
    src/core/logic/redactor.cpp
    src/core/logic/redactor.h
    src/core/logic/refresh_spread.h
    src/core/logic/rolling_stats.cpp
    src/core/logic/rolling_stats.h
    src/core/logic/run_stats.cpp
    src/core/logic/run_stats.h
    src/core/logic/secrets.cpp
    src/core/logic/secrets.h
    src/core/logic/sampled_frames.cpp
    src/core/logic/sampled_frames.h
    src/core/logic/self_time.cpp
    src/core/logic/load_order.cpp
    src/core/logic/load_order.h
    src/core/logic/script_parts.cpp
    src/core/logic/script_parts.h
    src/core/logic/self_time.h
    src/core/logic/sustain.h
    src/core/logic/trigger_compiler.cpp
    src/core/logic/trigger_compiler.h
    src/core/logic/trigger_evaluator.cpp
    src/core/logic/trigger_evaluator.h
    src/core/logic/trigger_program.h
    src/core/logic/turn_meter.cpp
    src/core/logic/turn_meter.h
    src/core/logic/turn_pace.h
    src/core/logic/unused_limit.h
    src/core/logic/value_summary.cpp
    src/core/logic/value_summary.h
    src/core/logic/value_format.cpp
    src/core/logic/value_format.h
    src/core/logic/worker_reading.h
    src/core/machine_names.cpp
    src/core/machine_names.h
)
target_include_directories(gubbins_logic PUBLIC src)
target_link_libraries(gubbins_logic PUBLIC Threads::Threads)
godot_native_cxx(gubbins_logic LIBRARY)
godot_native_warnings(gubbins_logic)

# The diagnose module's logic that needs no engine (rule
# filters and the rules engine): a static library of its own, linked into the extension when the module is built and
# always into the native tests.
add_library(
    gubbins_diagnose_logic STATIC
    src/modules/diagnose/logic/idle_hook.cpp
    src/modules/diagnose/logic/idle_hook.h
    src/modules/diagnose/logic/log_tally.cpp
    src/modules/diagnose/logic/log_tally.h
    src/modules/diagnose/logic/rule_engine.cpp
    src/modules/diagnose/logic/judged_time.h
    src/modules/diagnose/logic/rule_engine.h
    src/modules/diagnose/logic/rule_filter.cpp
    src/modules/diagnose/logic/rule_filter.h
)
target_include_directories(gubbins_diagnose_logic PUBLIC src)
target_link_libraries(gubbins_diagnose_logic PUBLIC gubbins_logic)
godot_native_cxx(gubbins_diagnose_logic LIBRARY)
godot_native_warnings(gubbins_diagnose_logic)

# The guide module's logic that needs no engine (the prompt template's parse, the fill and the cut to the size cap): a
# static library of its own, over the core's (the redactor), linked into the extension when the
# module is built and always into the native tests.
add_library(
    gubbins_guide_logic STATIC
    src/modules/guide/logic/prompt.cpp
    src/modules/guide/logic/prompt.h
)
target_include_directories(gubbins_guide_logic PUBLIC src)
target_link_libraries(gubbins_guide_logic PUBLIC gubbins_logic)
godot_native_cxx(gubbins_guide_logic LIBRARY)
godot_native_warnings(gubbins_guide_logic)

# The capture module's logic that needs no engine (the cost scopes' intern table, the threads' places, each thread's
# stack and ring, a
# frame's totals and the figures' windows, what a scope's calls noted, a capture's record, its CSV, JSON and Chrome
# trace text, and the hitch recorder's detection and log): a static library of its own, over the core's (rolling
# statistics, the frame split), linked into the extension when the module is built and always into the native tests.
add_library(
    gubbins_capture_logic STATIC
    src/modules/capture/logic/capture_csv.cpp
    src/modules/capture/logic/capture_csv.h
    src/modules/capture/logic/capture_json.cpp
    src/modules/capture/logic/capture_json.h
    src/modules/capture/logic/capture_names.h
    src/modules/capture/logic/capture_record.cpp
    src/modules/capture/logic/capture_record.h
    src/modules/capture/logic/capture_trace.cpp
    src/modules/capture/logic/capture_trace.h
    src/modules/capture/logic/export_text.cpp
    src/modules/capture/logic/export_text.h
    src/modules/capture/logic/gpu_track.cpp
    src/modules/capture/logic/gpu_track.h
    src/modules/capture/logic/frame_table.h
    src/modules/capture/logic/hitch_detector.cpp
    src/modules/capture/logic/hitch_detector.h
    src/modules/capture/logic/hitch_log.cpp
    src/modules/capture/logic/hitch_log.h
    src/modules/capture/logic/own_time.h
    src/modules/capture/logic/pending_watches.h
    src/modules/capture/logic/scaling_fit.cpp
    src/modules/capture/logic/scaling_fit.h
    src/modules/capture/logic/scope_names.h
    src/modules/capture/logic/scope_notes.cpp
    src/modules/capture/logic/scope_notes.h
    src/modules/capture/logic/scope_span.h
    src/modules/capture/logic/scope_totals.cpp
    src/modules/capture/logic/scope_totals.h
    src/modules/capture/logic/span_ring.h
    src/modules/capture/logic/sum_window.h
    src/modules/capture/logic/thread_places.cpp
    src/modules/capture/logic/thread_places.h
    src/modules/capture/logic/thread_scopes.cpp
    src/modules/capture/logic/thread_scopes.h
)
target_include_directories(gubbins_capture_logic PUBLIC src)
target_link_libraries(gubbins_capture_logic PUBLIC gubbins_logic Threads::Threads)
godot_native_cxx(gubbins_capture_logic LIBRARY)
godot_native_warnings(gubbins_capture_logic)

# The counters module's logic that needs no engine (a reading of the counters and why one has no value, the holds and
# the first rate dropped, the processor shares, the graphics engines' instances and load, and the texts of Linux's
# /proc and /sys files): a static library of its own, over the core's (the worker reading), linked into the extension
# when the module is built and always into the native tests.
add_library(
    gubbins_counters_logic STATIC
    src/modules/counters/logic/counter_reading.cpp
    src/modules/counters/logic/counter_reading.h
    src/modules/counters/logic/cpu_share.h
    src/modules/counters/logic/gpu_engines.cpp
    src/modules/counters/logic/gpu_engines.h
    src/modules/counters/logic/only_match.h
    src/modules/counters/logic/proc_text.cpp
    src/modules/counters/logic/proc_text.h
)
target_include_directories(gubbins_counters_logic PUBLIC src)
target_link_libraries(gubbins_counters_logic PUBLIC gubbins_logic)
godot_native_cxx(gubbins_counters_logic LIBRARY)
godot_native_warnings(gubbins_counters_logic)

# The gpu_passes module's logic that needs no engine (the timestamps' names, a frame's passes and a bounded run of
# frames, and the queue between the threads): a static library of its own, over the core's (run statistics), linked into
# the extension when the module is built and always into the native tests.
add_library(
    gubbins_gpu_passes_logic STATIC
    src/modules/gpu_passes/logic/frame_queue.h
    src/modules/gpu_passes/logic/pass_grammar.cpp
    src/modules/gpu_passes/logic/pass_grammar.h
    src/modules/gpu_passes/logic/pass_run.cpp
    src/modules/gpu_passes/logic/pass_run.h
    src/modules/gpu_passes/logic/pass_table.cpp
    src/modules/gpu_passes/logic/pass_table.h
    src/modules/gpu_passes/logic/pass_window.cpp
    src/modules/gpu_passes/logic/pass_window.h
    src/modules/gpu_passes/logic/ratio_histogram.cpp
    src/modules/gpu_passes/logic/ratio_histogram.h
)
target_include_directories(gubbins_gpu_passes_logic PUBLIC src)
target_link_libraries(gubbins_gpu_passes_logic PUBLIC gubbins_logic)
godot_native_cxx(gubbins_gpu_passes_logic LIBRARY)
godot_native_warnings(gubbins_gpu_passes_logic)

# The benchmark module's logic that needs no engine (the exact rank statistics, the verdict of a limit and of a change,
# and a run's samples): a static library of its own, over the core's (run statistics), linked into the extension when the
# module is built and always into the native tests.
add_library(
    gubbins_benchmark_logic STATIC
    src/modules/benchmark/logic/figure_samples.cpp
    src/modules/benchmark/logic/figure_samples.h
    src/modules/benchmark/logic/frame_gate.h
    src/modules/benchmark/logic/judgement.cpp
    src/modules/benchmark/logic/judgement.h
    src/modules/benchmark/logic/message_list.cpp
    src/modules/benchmark/logic/message_list.h
    src/modules/benchmark/logic/pace_watch.h
)
target_include_directories(gubbins_benchmark_logic PUBLIC src)
target_link_libraries(gubbins_benchmark_logic PUBLIC gubbins_logic)
godot_native_cxx(gubbins_benchmark_logic LIBRARY)
godot_native_warnings(gubbins_benchmark_logic)

# The remote module's link, which needs no engine (its message form, token, carrier, session file and desk): a static
# library of its own, over the core's (the redactor), for the game's end of the link, the pitwall program's end and the
# native tests, so all three run the same code. Its carrier and what it asks of the system are one pair of files a
# platform.
if(WIN32)
    set(GUBBINS_REMOTE_PLATFORM src/modules/remote/platform/local_socket_windows.cpp
        src/modules/remote/platform/system_windows.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(GUBBINS_REMOTE_PLATFORM src/modules/remote/platform/local_socket_linux.cpp
        src/modules/remote/platform/system_linux.cpp)
else()
    set(GUBBINS_REMOTE_PLATFORM src/modules/remote/platform/unsupported.cpp)
endif()
# The JSON reader of the link: one C file, compiled here so it takes the suite's own flags and no more.
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/extern/yyjson/src/yyjson.c")
    message(FATAL_ERROR "godotGubbins: the link needs the yyjson submodule; run `git submodule update --init`.")
endif()
add_library(yyjson STATIC extern/yyjson/src/yyjson.c)
target_include_directories(yyjson SYSTEM PUBLIC extern/yyjson/src)
set_target_properties(yyjson PROPERTIES C_VISIBILITY_PRESET hidden POSITION_INDEPENDENT_CODE ON)
add_library(
    gubbins_remote_logic STATIC
    src/modules/remote/logic/desk.cpp
    src/modules/remote/logic/desk.h
    src/modules/remote/logic/experiment_texts.cpp
    src/modules/remote/logic/experiment_texts.h
    src/modules/remote/logic/frame_text.cpp
    src/modules/remote/logic/frame_text.h
    src/modules/remote/logic/folder_files.cpp
    src/modules/remote/logic/folder_files.h
    src/modules/remote/logic/input_plan.cpp
    src/modules/remote/logic/input_plan.h
    src/modules/remote/logic/json.h
    src/modules/remote/logic/kept_runs.cpp
    src/modules/remote/logic/kept_runs.h
    src/modules/remote/logic/pad.cpp
    src/modules/remote/logic/pad.h
    src/modules/remote/logic/log_matches.cpp
    src/modules/remote/logic/log_matches.h
    src/modules/remote/logic/budget_judge.h
    src/modules/remote/logic/budget_row.h
    src/modules/remote/logic/budget_run.cpp
    src/modules/remote/logic/budget_run.h
    src/modules/remote/logic/kept_row.h
    src/modules/remote/logic/budget_texts.cpp
    src/modules/remote/logic/budget_texts.h
    src/modules/remote/logic/watch_episode.h
    src/modules/remote/logic/mark_key.cpp
    src/modules/remote/logic/mark_key.h
    src/modules/remote/logic/mark_run.h
    src/modules/remote/logic/moment.cpp
    src/modules/remote/logic/moment.h
    src/modules/remote/logic/log_ring.cpp
    src/modules/remote/logic/log_ring.h
    src/modules/remote/logic/long_frames.cpp
    src/modules/remote/logic/long_frames.h
    src/modules/remote/logic/message.cpp
    src/modules/remote/logic/message.h
    src/modules/remote/logic/node_text.cpp
    src/modules/remote/logic/node_text.h
    src/modules/remote/logic/path_text.h
    src/modules/remote/logic/pause_hold.cpp
    src/modules/remote/logic/pause_hold.h
    src/modules/remote/logic/picture.cpp
    src/modules/remote/logic/picture.h
    src/modules/remote/logic/recorded_run.cpp
    src/modules/remote/logic/recorded_run.h
    src/modules/remote/logic/rights.h
    src/modules/remote/logic/change_time.cpp
    src/modules/remote/logic/change_time.h
    src/modules/remote/logic/reload_texts.cpp
    src/modules/remote/logic/reload_texts.h
    src/modules/remote/logic/script_hash.h
    src/modules/remote/logic/session_file.cpp
    src/modules/remote/logic/session_file.h
    src/modules/remote/logic/stable_hash.h
    src/modules/remote/logic/token.cpp
    src/modules/remote/logic/token.h
    src/modules/remote/logic/valid_text.cpp
    src/modules/remote/logic/valid_text.h
    src/modules/remote/logic/value_record.cpp
    src/modules/remote/logic/value_record.h
    src/modules/remote/logic/watch_events.cpp
    src/modules/remote/logic/watch_events.h
    src/modules/remote/logic/watch_limits.cpp
    src/modules/remote/logic/watch_limits.h
    src/modules/remote/logic/watch_plan.cpp
    src/modules/remote/logic/watch_plan.h
    src/modules/remote/logic/watch_ring.h
    src/modules/remote/logic/watch_texts.cpp
    src/modules/remote/logic/watch_texts.h
    src/modules/remote/logic/watch_unknown.h
    src/modules/remote/platform/local_socket.h
    src/modules/remote/platform/system.h
    ${GUBBINS_REMOTE_PLATFORM}
)
target_include_directories(gubbins_remote_logic PUBLIC src)
target_link_libraries(gubbins_remote_logic PUBLIC gubbins_logic yyjson Threads::Threads)
if(WIN32)
    target_link_libraries(gubbins_remote_logic PRIVATE bcrypt advapi32 shell32 user32)
endif()
godot_native_cxx(gubbins_remote_logic LIBRARY)
godot_native_warnings(gubbins_remote_logic)

# The pitwall program's logic: the Model Context Protocol and the tools behind it, over the link. A static library of its
# own for the program and the native tests. Nothing of it is in the extension.
if(WIN32)
    set(GUBBINS_PITWALL_PLATFORM src/pitwall/platform/child_process_windows.cpp src/pitwall/platform/file_space_windows.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(GUBBINS_PITWALL_PLATFORM src/pitwall/platform/child_process_linux.cpp src/pitwall/platform/file_space_linux.cpp)
endif()
set(GUBBINS_SKILL addons/gubbins/skills/pitwall)
set(GUBBINS_PITWALL_GUIDES "${CMAKE_CURRENT_BINARY_DIR}/generated/pitwall_guides.gen.cpp")
gubbins_embed_guides("${GUBBINS_PITWALL_GUIDES}" start=${GUBBINS_SKILL}/SKILL.md
    connect=${GUBBINS_SKILL}/guides/connect.md logs=${GUBBINS_SKILL}/guides/logs.md
    hang=${GUBBINS_SKILL}/guides/hang.md waits=${GUBBINS_SKILL}/guides/waits.md
    crash=${GUBBINS_SKILL}/guides/crash.md compare=${GUBBINS_SKILL}/guides/compare.md
    inspect=${GUBBINS_SKILL}/guides/inspect.md performance=${GUBBINS_SKILL}/guides/performance.md short-list=${GUBBINS_SKILL}/guides/short-list.md figures=${GUBBINS_SKILL}/guides/figures.md reload=${GUBBINS_SKILL}/guides/reload.md
    moment=${GUBBINS_SKILL}/guides/moment.md budget=${GUBBINS_SKILL}/guides/budget.md
    experiment=${GUBBINS_SKILL}/guides/experiment.md input=${GUBBINS_SKILL}/guides/input.md
    drag=${GUBBINS_SKILL}/guides/drag.md
    world=${GUBBINS_SKILL}/guides/world.md touch=${GUBBINS_SKILL}/guides/touch.md
    picture=${GUBBINS_SKILL}/guides/picture.md
    privacy=${GUBBINS_SKILL}/guides/privacy.md watch=${GUBBINS_SKILL}/guides/watch.md reference=docs/pitwall.md)
add_library(
    gubbins_pitwall_logic STATIC
    "${GUBBINS_PITWALL_GUIDES}"
    src/pitwall/game_finder.cpp
    src/pitwall/game_finder.h
    src/pitwall/game_link.cpp
    src/pitwall/game_link.h
    src/pitwall/held_links.cpp
    src/pitwall/held_links.h
    src/pitwall/kept_watches.cpp
    src/pitwall/kept_watches.h
    src/pitwall/watch_runs.cpp
    src/pitwall/watch_runs.h
    src/pitwall/guides.cpp
    src/pitwall/guides.h
    src/pitwall/lifeline.cpp
    src/pitwall/lifeline.h
    src/pitwall/log_file.cpp
    src/pitwall/log_file.h
    src/pitwall/mcp_server.cpp
    src/pitwall/mcp_server.h
    src/pitwall/experiment_tool.cpp
    src/pitwall/figures_tool.cpp
    src/pitwall/performance_tool.cpp
    src/pitwall/platform/child_process.h
    src/pitwall/platform/file_space.h
    src/pitwall/program_options.cpp
    src/pitwall/program_options.h
    src/pitwall/project_scripts.cpp
    src/pitwall/project_scripts.h
    src/pitwall/reply.cpp
    src/pitwall/reply.h
    src/pitwall/run_comparison.cpp
    src/pitwall/run_comparison.h
    src/pitwall/schema_check.cpp
    src/pitwall/schema_check.h
    src/pitwall/session_texts.cpp
    src/pitwall/session_texts.h
    src/pitwall/session_tool.cpp
    src/pitwall/started_game.cpp
    src/pitwall/started_game.h
    src/pitwall/started_games.cpp
    src/pitwall/started_games.h
    src/pitwall/tool_definitions.h
    src/pitwall/tool_support.cpp
    src/pitwall/tool_support.h
    src/pitwall/tools.cpp
    src/pitwall/tools.h
    src/pitwall/wait_loops.cpp
    src/pitwall/wait_loops.h
    src/pitwall/work_meter.cpp
    src/pitwall/work_meter.h
    ${GUBBINS_PITWALL_PLATFORM}
)
target_include_directories(gubbins_pitwall_logic PUBLIC src)
target_link_libraries(gubbins_pitwall_logic PUBLIC gubbins_remote_logic)
godot_native_cxx(gubbins_pitwall_logic LIBRARY)
godot_native_warnings(gubbins_pitwall_logic)

# The program that a coding agent's client starts, beside the libraries of the addon.
add_executable(pitwall src/pitwall/main.cpp)
target_link_libraries(pitwall PRIVATE gubbins_pitwall_logic)
target_compile_definitions(pitwall PRIVATE GUBBINS_VERSION="${PROJECT_VERSION}")
godot_native_cxx(pitwall)
set_target_properties(pitwall PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}/addons/gubbins/bin>")
godot_native_warnings(pitwall)
if(NOT MSVC)
    # As in the libraries: the program must run where the compiler's own libraries are older or missing.
    target_link_options(pitwall PRIVATE -static-libgcc -static-libstdc++)
endif()

# The xr module's logic that needs no engine (whether the library loads early, the headset's refresh interval, its frames'
# record and figures with why one has no value, and whether foveation applies): a static library of its own, linked into
# the extension when the module is built and always into the native tests.
add_library(
    gubbins_xr_logic STATIC
    src/modules/xr/logic/foveation.h
    src/modules/xr/logic/frame_log.cpp
    src/modules/xr/logic/frame_log.h
    src/modules/xr/logic/headset.cpp
    src/modules/xr/logic/headset.h
    src/modules/xr/logic/load_rule.h
    src/modules/xr/logic/refresh_interval.cpp
    src/modules/xr/logic/refresh_interval.h
)
target_include_directories(gubbins_xr_logic PUBLIC src)
target_link_libraries(gubbins_xr_logic PUBLIC Threads::Threads)
godot_native_cxx(gubbins_xr_logic LIBRARY)
godot_native_warnings(gubbins_xr_logic)

# The advisor module's logic that needs no engine (the GDScript reader, the engine's names it knows, the static read of a
# script with its marks, the metrics of a hot path, the calibration's entries and the rewrite rules' verdict): a static
# library of its own, over the core's (value text) and the diagnose module's (the trigger language, overrides and load
# problems), linked into the extension when the module is built and always into the native tests.
add_library(
    gubbins_advisor_logic STATIC
    src/modules/advisor/logic/calibration.cpp
    src/modules/advisor/logic/calibration.h
    src/modules/advisor/logic/engine_api.cpp
    src/modules/advisor/logic/engine_api.h
    src/modules/advisor/logic/engine_api_table.inc
    src/modules/advisor/logic/expression.cpp
    src/modules/advisor/logic/expression.h
    src/modules/advisor/logic/gdscript_names.cpp
    src/modules/advisor/logic/gdscript_names.h
    src/modules/advisor/logic/hot_path_metrics.cpp
    src/modules/advisor/logic/hot_path_metrics.h
    src/modules/advisor/logic/kernel_check.cpp
    src/modules/advisor/logic/kernel_check.h
    src/modules/advisor/logic/measuring_window.h
    src/modules/advisor/logic/path_proof.cpp
    src/modules/advisor/logic/path_proof.h
    src/modules/advisor/logic/mark_proof.h
    src/modules/advisor/logic/rewrite_target.h
    src/modules/advisor/logic/scope_flow.cpp
    src/modules/advisor/logic/scope_flow.h
    src/modules/advisor/logic/script_facts.cpp
    src/modules/advisor/logic/script_facts.h
    src/modules/advisor/logic/script_text.h
    src/modules/advisor/logic/sentence.cpp
    src/modules/advisor/logic/sentence.h
    src/modules/advisor/logic/static_read.cpp
    src/modules/advisor/logic/static_read.h
    src/modules/advisor/logic/type_probe.cpp
    src/modules/advisor/logic/type_probe.h
    src/modules/advisor/logic/verdict.cpp
    src/modules/advisor/logic/verdict.h
)
target_include_directories(gubbins_advisor_logic PUBLIC src)
target_link_libraries(gubbins_advisor_logic PUBLIC gubbins_logic gubbins_diagnose_logic)
godot_native_cxx(gubbins_advisor_logic LIBRARY)
godot_native_warnings(gubbins_advisor_logic)

# The core's engines on a desktop that no screen shows: one file a platform.
if(WIN32)
    set(GUBBINS_CORE_PLATFORM src/core/platform/unseen_process_windows.cpp src/core/platform/windows_text.h)
else()
    set(GUBBINS_CORE_PLATFORM src/core/platform/unseen_process_none.cpp)
endif()

# The reader of the machine's memory: one file a platform.
if(WIN32)
    set(GUBBINS_MEMORY_PLATFORM src/core/platform/machine_memory_windows.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(GUBBINS_MEMORY_PLATFORM src/core/platform/machine_memory_linux.cpp)
else()
    set(GUBBINS_MEMORY_PLATFORM src/core/platform/machine_memory_none.cpp)
endif()

# The refresh rate of the screen. Only Windows tells it to a thread that is not the engine's: one file a platform.
if(WIN32)
    set(GUBBINS_SCREEN_PLATFORM src/core/platform/screen_rate_windows.cpp)
else()
    set(GUBBINS_SCREEN_PLATFORM src/core/platform/screen_rate_engine.cpp)
endif()

# The counters' reader of the platform: one file a platform, the only place its calls are made.
if(WIN32)
    set(GUBBINS_COUNTERS_PLATFORM src/modules/counters/platform/counters_windows.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(GUBBINS_COUNTERS_PLATFORM src/modules/counters/platform/counters_linux.cpp)
else()
    set(GUBBINS_COUNTERS_PLATFORM src/modules/counters/platform/counters_unsupported.cpp)
endif()

# The xr module's conversion of the OpenXR runtime's times to the engine's clock: one file a platform.
if(WIN32)
    set(GUBBINS_XR_PLATFORM src/modules/xr/platform/display_clock_windows.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(GUBBINS_XR_PLATFORM src/modules/xr/platform/display_clock_linux.cpp)
else()
    set(GUBBINS_XR_PLATFORM src/modules/xr/platform/display_clock_unsupported.cpp)
endif()

# Every module is compiled into this one library.
add_library(gubbins SHARED)
godot_native_extension(gubbins NAME gubbins OUTPUT_DIR "${CMAKE_BINARY_DIR}/addons/gubbins/bin")

target_sources(gubbins PRIVATE src/register_types.cpp src/register_types.h)
target_include_directories(gubbins PRIVATE src addons/gubbins/include)
target_compile_definitions(gubbins PRIVATE GUBBINS_VERSION="${PROJECT_VERSION}")
# The machine memory reader and the counters' reader each run on a thread of the library's own.
target_link_libraries(gubbins PRIVATE gubbins_logic Threads::Threads)

gubbins_module(
    core
    REQUIRED
    SOURCES
        ${GUBBINS_CORE_PLATFORM}
        ${GUBBINS_MEMORY_PLATFORM}
        ${GUBBINS_SCREEN_PLATFORM}
        src/core/platform/screen_rate.h
        src/core/platform/machine_memory.h
        src/core/platform/thread_work.cpp
        src/core/platform/thread_work.h
        src/core/platform/unseen_process.h
        src/core/agent_link.h
        src/core/agent_findings.cpp
        src/core/agent_findings.h
        src/core/background_writer.cpp
        src/core/background_writer.h
        src/core/baseline_list.cpp
        src/core/baseline_list.h
        src/core/changed_signal.h
        src/core/core_module.cpp
        src/core/palettes.h
        src/core/display_settings.cpp
        src/core/display_settings.h
        src/core/draw/canvas_item.h
        src/core/draw/glyph_batch.cpp
        src/core/draw/glyph_batch.h
        src/core/draw/glyph_set.cpp
        src/core/draw/glyph_set.h
        src/core/draw/graph_guides.h
        src/core/draw/graph_lag.h
        src/core/draw/graph_strip.cpp
        src/core/draw/graph_strip.h
        src/core/draw/shaped_texts.cpp
        src/core/draw/shaped_texts.h
        src/core/draw/shared_state.h
        src/core/draw/text_cell.cpp
        src/core/draw/text_cell.h
        src/core/draw/text_cut.cpp
        src/core/draw/text_cut.h
        src/core/draw/text_style.cpp
        src/core/draw/text_style.h
        src/core/headless.cpp
        src/core/headless.h
        src/core/main_environment.cpp
        src/core/main_environment.h
        src/core/scattering_use.cpp
        src/core/scattering_use.h
        src/core/visual_effects.cpp
        src/core/visual_effects.h
        src/core/figures/figure_catalogue.cpp
        src/core/figures/figure_catalogue.h
        src/core/figures/figure_family.h
        src/core/figures/figure_band.cpp
        src/core/figures/figure_band.h
        src/core/figures/figure_hold.cpp
        src/core/figures/figure_hold.h
        src/core/figures/figure_need.cpp
        src/core/figures/figure_need.h
        src/core/figures/figure_text.cpp
        src/core/figures/figure_text.h
        src/core/figures/figure_table.h
        src/core/figures/frame_reading.cpp
        src/core/figures/frame_reading.h
        src/core/figures/gubbins_figure_reader.cpp
        src/core/figures/gubbins_figure_reader.h
        src/core/figures/live_figures.cpp
        src/core/figures/live_figures.h
        src/core/figures/windowed_figures.cpp
        src/core/figures/windowed_figures.h
        src/core/gubbins_budget.cpp
        src/core/gubbins_budget.h
        src/core/gubbins_census.cpp
        src/core/gubbins_census.h
        src/core/gubbins_child_engine.cpp
        src/core/gubbins_child_engine.h
        src/core/gubbins_figures.cpp
        src/core/gubbins_figures.h
        src/core/gubbins_host.cpp
        src/core/gubbins_host.h
        src/core/gubbins_info.cpp
        src/core/gubbins_info.h
        src/core/gubbins_machine_memory.cpp
        src/core/gubbins_machine_memory.h
        src/core/gubbins_modules.cpp
        src/core/gubbins_modules.h
        src/core/motion.cpp
        src/core/motion.h
        src/core/gubbins_probes.cpp
        src/core/gubbins_probes.h
        src/core/gubbins_redactor.cpp
        src/core/gubbins_redactor.h
        src/core/gubbins_run_stats.cpp
        src/core/gubbins_run_stats.h
        src/core/gubbins_sampler.cpp
        src/core/gubbins_sampler.h
        src/core/gubbins_source.cpp
        src/core/gubbins_source.h
        src/core/gubbins_ui_theme.cpp
        src/core/gubbins_ui_theme.h
        src/core/headset_link.cpp
        src/core/headset_link.h
        src/core/hitch_marks.cpp
        src/core/hitch_marks.h
        src/core/gpu_pass_track.cpp
        src/core/gpu_pass_track.h
        src/core/load_resource.h
        src/core/main_loop_hooks.cpp
        src/core/main_loop_hooks.h
        src/core/log_listener.cpp
        src/core/log_listener.h
        src/core/module_definition.h
        src/core/project_setting.h
        src/core/resource_packs.cpp
        src/core/resource_packs.h
        src/core/run_environment.cpp
        src/core/run_environment.h
        src/core/running_tree.h
        src/core/text.h
        src/core/tree_walk.cpp
        src/core/tree_walk.h
        src/core/ui_theme_slot.h
        src/core/variant_number.h
)
gubbins_module(
    redline
    DEPENDS core
    SOURCES
        src/modules/redline/bar_layer.cpp
        src/modules/redline/bar_layer.h
        src/modules/redline/board_graph.cpp
        src/modules/redline/board_graph.h
        src/modules/redline/body_scroll_bar.cpp
        src/modules/redline/body_scroll_bar.h
        src/modules/redline/budget_meter.cpp
        src/modules/redline/budget_meter.h
        src/modules/redline/frame_summary.cpp
        src/modules/redline/frame_summary.h
        src/modules/redline/graph_head.cpp
        src/modules/redline/graph_head.h
        src/modules/redline/gubbins_board.cpp
        src/modules/redline/gubbins_board.h
        src/modules/redline/gubbins_layout.cpp
        src/modules/redline/gubbins_layout.h
        src/modules/redline/gubbins_overlay.cpp
        src/modules/redline/gubbins_overlay.h
        src/modules/redline/gubbins_panel_view.cpp
        src/modules/redline/gubbins_panel_view.h
        src/modules/redline/gubbins_pins.cpp
        src/modules/redline/gubbins_pins.h
        src/modules/redline/panel_costs.cpp
        src/modules/redline/panel_costs.h
        src/modules/redline/redline_module.cpp
        src/modules/redline/keyboard_tip.cpp
        src/modules/redline/keyboard_tip.h
        src/modules/redline/row_dress.cpp
        src/modules/redline/row_dress.h
        src/modules/redline/table_cells.cpp
        src/modules/redline/table_cells.h
)
gubbins_module(
    diagnose
    DEPENDS core
    LIBRARIES gubbins_diagnose_logic
    SOURCES
        src/modules/diagnose/bound_by_feed.cpp
        src/modules/diagnose/bound_by_feed.h
        src/modules/diagnose/diagnose_module.cpp
        src/modules/diagnose/ended_findings.h
        src/modules/diagnose/gubbins_bound_by.cpp
        src/modules/diagnose/gubbins_bound_by.h
        src/modules/diagnose/gubbins_diagnosis.cpp
        src/modules/diagnose/gubbins_diagnosis.h
        src/modules/diagnose/gubbins_finding.cpp
        src/modules/diagnose/gubbins_finding.h
        src/modules/diagnose/gubbins_rule.cpp
        src/modules/diagnose/gubbins_rule.h
        src/modules/diagnose/gubbins_scripted_metrics.cpp
        src/modules/diagnose/gubbins_scripted_metrics.h
        src/modules/diagnose/gubbins_verify_source.cpp
        src/modules/diagnose/gubbins_verify_source.h
        src/modules/diagnose/hook_scan.cpp
        src/modules/diagnose/hook_scan.h
        src/modules/diagnose/live_metrics.cpp
        src/modules/diagnose/live_metrics.h
        src/modules/diagnose/log_figures.cpp
        src/modules/diagnose/log_figures.h
        src/modules/diagnose/log_meter.cpp
        src/modules/diagnose/log_meter.h
        src/modules/diagnose/metric_feed.h
        src/modules/diagnose/rule_packs.cpp
        src/modules/diagnose/rule_packs.h
)
gubbins_module(
    guide
    DEPENDS core diagnose
    LIBRARIES gubbins_guide_logic
    SOURCES
        src/modules/guide/clipboard.h
        src/modules/guide/eased_layer.cpp
        src/modules/guide/eased_layer.h
        src/modules/guide/clause_text.cpp
        src/modules/guide/clause_text.h
        src/modules/guide/finding_prompts.cpp
        src/modules/guide/finding_row.cpp
        src/modules/guide/finding_row.h
        src/modules/guide/finding_controls.cpp
        src/modules/guide/finding_controls.h
        src/modules/guide/finding_prompts.h
        src/modules/guide/guidance_text.cpp
        src/modules/guide/guidance_text.h
        src/modules/guide/guide_module.cpp
        src/modules/guide/guide_settings.cpp
        src/modules/guide/guide_settings.h
        src/modules/guide/gubbins_evidence.cpp
        src/modules/guide/gubbins_evidence.h
        src/modules/guide/gubbins_evidence_writer.cpp
        src/modules/guide/gubbins_evidence_writer.h
        src/modules/guide/gubbins_findings_view.cpp
        src/modules/guide/gubbins_findings_view.h
        src/modules/guide/gubbins_guidance.cpp
        src/modules/guide/gubbins_guidance.h
        src/modules/guide/gubbins_guidebook.cpp
        src/modules/guide/gubbins_guidebook.h
        src/modules/guide/gubbins_prompt_builder.cpp
        src/modules/guide/gubbins_prompt_builder.h
        src/modules/guide/gubbins_prompt_preview.cpp
        src/modules/guide/gubbins_prompt_preview.h
        src/modules/guide/gubbins_prompt_template.cpp
        src/modules/guide/gubbins_prompt_template.h
        src/modules/guide/gubbins_rewrite_source.cpp
        src/modules/guide/gubbins_rewrite_source.h
        src/modules/guide/gubbins_scripted_rewrite_source.cpp
        src/modules/guide/gubbins_scripted_rewrite_source.h
        src/modules/guide/linked_findings.cpp
        src/modules/guide/linked_findings.h
        src/modules/guide/prompt_blocks.cpp
        src/modules/guide/prompt_blocks.h
        src/modules/guide/verdict_form.cpp
        src/modules/guide/verdict_form.h
)
gubbins_module(
    capture
    DEPENDS core
    LIBRARIES gubbins_capture_logic
    SOURCES
        addons/gubbins/include/gubbins_scope.hpp
        src/modules/capture/canvas_look.cpp
        src/modules/capture/canvas_look.h
        src/modules/capture/capture_counters.cpp
        src/modules/capture/capture_counters.h
        src/modules/capture/capture_module.cpp
        src/modules/capture/capture_settings.cpp
        src/modules/capture/capture_settings.h
        src/modules/capture/gubbins_capture.cpp
        src/modules/capture/gubbins_capture.h
        src/modules/capture/gubbins_capture_writer.cpp
        src/modules/capture/gubbins_capture_writer.h
        src/modules/capture/gubbins_hitch.cpp
        src/modules/capture/gubbins_hitch.h
        src/modules/capture/gubbins_hitch_recorder.cpp
        src/modules/capture/gubbins_hitch_recorder.h
        src/modules/capture/gubbins_scope.cpp
        src/modules/capture/gubbins_scope.h
        src/modules/capture/hitch_figures.cpp
        src/modules/capture/hitch_figures.h
        src/modules/capture/name_key.h
        src/modules/capture/scope_calls.h
        src/modules/capture/scope_figures.cpp
        src/modules/capture/scope_figures.h
        src/modules/capture/scope_helper_check.cpp
        src/modules/capture/scope_recorder.cpp
        src/modules/capture/scope_recorder.h
        src/modules/capture/scope_sight.cpp
        src/modules/capture/scope_sight.h
)
gubbins_module(
    counters
    DEPENDS core
    LIBRARIES gubbins_counters_logic
    SOURCES
        ${GUBBINS_COUNTERS_PLATFORM}
        src/modules/counters/counter_figures.cpp
        src/modules/counters/counter_figures.h
        src/modules/counters/counter_reader.cpp
        src/modules/counters/counter_reader.h
        src/modules/counters/counters_module.cpp
        src/modules/counters/counters_settings.h
        src/modules/counters/gubbins_counters.cpp
        src/modules/counters/gubbins_counters.h
        src/modules/counters/platform/counters_platform.h
)
gubbins_module(
    gpu_passes
    DEPENDS core
    LIBRARIES gubbins_gpu_passes_logic
    SOURCES
        src/modules/gpu_passes/gpu_passes_module.cpp
        src/modules/gpu_passes/gpu_passes_settings.cpp
        src/modules/gpu_passes/gpu_passes_settings.h
        src/modules/gpu_passes/gubbins_gpu_pass_result.cpp
        src/modules/gpu_passes/gubbins_gpu_pass_result.h
        src/modules/gpu_passes/gubbins_gpu_pass_run.cpp
        src/modules/gpu_passes/gubbins_gpu_pass_run.h
        src/modules/gpu_passes/gubbins_gpu_passes.cpp
        src/modules/gpu_passes/gubbins_gpu_passes.h
        src/modules/gpu_passes/mark_feed.cpp
        src/modules/gpu_passes/mark_feed.h
        src/modules/gpu_passes/pass_figures.cpp
        src/modules/gpu_passes/pass_figures.h
        src/modules/gpu_passes/pass_meter.cpp
        src/modules/gpu_passes/pass_meter.h
        src/modules/gpu_passes/pass_table_figure.cpp
        src/modules/gpu_passes/pass_table_figure.h
        src/modules/gpu_passes/pass_track.cpp
        src/modules/gpu_passes/pass_track.h
)
gubbins_module(
    advisor
    DEPENDS core diagnose guide
    LIBRARIES gubbins_advisor_logic
    SOURCES
        src/modules/advisor/advisor_module.cpp
        src/modules/advisor/advisor_settings.cpp
        src/modules/advisor/advisor_settings.h
        src/modules/advisor/gubbins_advice.cpp
        src/modules/advisor/gubbins_advice.h
        src/modules/advisor/gubbins_advisor.cpp
        src/modules/advisor/gubbins_advisor.h
        src/modules/advisor/gubbins_calibration.cpp
        src/modules/advisor/gubbins_calibration.h
        src/modules/advisor/gubbins_rewrite_evidence.cpp
        src/modules/advisor/gubbins_rewrite_evidence.h
        src/modules/advisor/gubbins_rewrite_prompt_builder.cpp
        src/modules/advisor/gubbins_rewrite_prompt_builder.h
        src/modules/advisor/gubbins_rewrite_rule.cpp
        src/modules/advisor/gubbins_rewrite_rule.h
        src/modules/advisor/gubbins_static_read.cpp
        src/modules/advisor/gubbins_static_read.h
        src/modules/advisor/hot_path_gauge.cpp
        src/modules/advisor/hot_path_gauge.h
        src/modules/advisor/rewrite_judge.cpp
        src/modules/advisor/rewrite_judge.h
        src/modules/advisor/scope_site_index.cpp
        src/modules/advisor/scope_site_index.h
        src/modules/advisor/sentence_text.h
        src/modules/advisor/type_reader.cpp
        src/modules/advisor/type_reader.h
)
gubbins_module(
    benchmark
    DEPENDS core capture gpu_passes
    LIBRARIES gubbins_benchmark_logic
    SOURCES
        src/modules/benchmark/benchmark_module.cpp
        src/modules/benchmark/benchmark_report_form.cpp
        src/modules/benchmark/benchmark_report_form.h
        src/modules/benchmark/benchmark_settings.cpp
        src/modules/benchmark/benchmark_settings.h
        src/modules/benchmark/gubbins_benchmark.cpp
        src/modules/benchmark/gubbins_benchmark.h
        src/modules/benchmark/gubbins_benchmark_comparison.cpp
        src/modules/benchmark/gubbins_benchmark_comparison.h
        src/modules/benchmark/gubbins_benchmark_report.cpp
        src/modules/benchmark/gubbins_benchmark_report.h
        src/modules/benchmark/gubbins_benchmark_run.cpp
        src/modules/benchmark/gubbins_benchmark_run.h
        src/modules/benchmark/run_log.cpp
        src/modules/benchmark/run_log.h
)
# The link opens only in a development build: a game that players have cannot be read or changed through it.
gubbins_module(
    remote
    DEBUG_ONLY
    DEPENDS core
    LIBRARIES gubbins_remote_logic
    SOURCES
        src/modules/remote/gubbins_remote.cpp
        src/modules/remote/gubbins_remote.h
        src/modules/remote/figures_calls.cpp
        src/modules/remote/figures_calls.h
        src/modules/remote/findings_calls.cpp
        src/modules/remote/findings_calls.h
        src/modules/remote/fixed_time.cpp
        src/modules/remote/fixed_time.h
        src/modules/remote/game_start.cpp
        src/modules/remote/game_start.h
        src/modules/remote/headless_view.cpp
        src/modules/remote/headless_view.h
        src/modules/remote/headset.h
        src/modules/remote/input_call.cpp
        src/modules/remote/input_call.h
        src/modules/remote/change_places.cpp
        src/modules/remote/change_places.h
        src/modules/remote/control_map.cpp
        src/modules/remote/control_map.h
        src/modules/remote/experiment.cpp
        src/modules/remote/experiment.h
        src/modules/remote/code_place.cpp
        src/modules/remote/code_place.h
        src/modules/remote/effects_work.cpp
        src/modules/remote/effects_work.h
        src/modules/remote/experiment_answer.cpp
        src/modules/remote/experiment_answer.h
        src/modules/remote/experiment_calls.cpp
        src/modules/remote/experiment_calls.h
        src/modules/remote/experiment_guard.cpp
        src/modules/remote/experiment_guard.h
        src/modules/remote/frame_drawer.cpp
        src/modules/remote/frame_drawer.h
        src/modules/remote/frame_pace.cpp
        src/modules/remote/frame_pace.h
        src/modules/remote/other_load.cpp
        src/modules/remote/other_load.h
        src/modules/remote/reload_work.cpp
        src/modules/remote/reload_work.h
        src/modules/remote/not_measured.cpp
        src/modules/remote/not_measured.h
        src/modules/remote/still_cover.cpp
        src/modules/remote/still_cover.h
        src/modules/remote/top_canvas.cpp
        src/modules/remote/top_canvas.h
        src/modules/remote/change_notice.cpp
        src/modules/remote/change_notice.h
        src/modules/remote/notice_card.cpp
        src/modules/remote/notice_card.h
        src/modules/remote/person_marks.cpp
        src/modules/remote/person_marks.h
        src/modules/remote/input_aim.cpp
        src/modules/remote/input_aim.h
        src/modules/remote/input_click.cpp
        src/modules/remote/input_click.h
        src/modules/remote/input_command.cpp
        src/modules/remote/input_command.h
        src/modules/remote/input_drag.cpp
        src/modules/remote/input_drag.h
        src/modules/remote/input_sender.cpp
        src/modules/remote/input_sender.h
        src/modules/remote/input_target.cpp
        src/modules/remote/input_target.h
        src/modules/remote/inspect_calls.cpp
        src/modules/remote/inspect_calls.h
        src/modules/remote/node_value.cpp
        src/modules/remote/node_value.h
        src/modules/remote/node_access.cpp
        src/modules/remote/node_access.h
        src/modules/remote/budget_choice.cpp
        src/modules/remote/budget_choice.h
        src/modules/remote/budget_watch.cpp
        src/modules/remote/budget_watch.h
        src/modules/remote/live_watch.cpp
        src/modules/remote/live_watch.h
        src/modules/remote/live_watches.cpp
        src/modules/remote/live_watches.h
        src/modules/remote/long_frame_reader.cpp
        src/modules/remote/long_frame_reader.h
        src/modules/remote/log_keeper.cpp
        src/modules/remote/log_keeper.h
        src/modules/remote/mark_pictures.cpp
        src/modules/remote/mark_pictures.h
        src/modules/remote/open_windows.cpp
        src/modules/remote/open_windows.h
        src/modules/remote/picture_call.cpp
        src/modules/remote/picture_call.h
        src/modules/remote/random_seed.cpp
        src/modules/remote/random_seed.h
        src/modules/remote/remote_calls.cpp
        src/modules/remote/remote_calls.h
        src/modules/remote/remote_link.cpp
        src/modules/remote/remote_link.h
        src/modules/remote/remote_module.cpp
        src/modules/remote/time_control.cpp
        src/modules/remote/time_control.h
        src/modules/remote/scripts_call.cpp
        src/modules/remote/scripts_call.h
        src/modules/remote/waits_call.cpp
        src/modules/remote/waits_call.h
        src/modules/remote/watch_calls.cpp
        src/modules/remote/watch_calls.h
        src/modules/remote/window_picture.cpp
        src/modules/remote/window_picture.h
        src/modules/remote/world_target.cpp
        src/modules/remote/world_target.h
        src/modules/remote/value_text.cpp
        src/modules/remote/value_text.h
)
gubbins_module(
    xr
    DEPENDS core
    LIBRARIES gubbins_xr_logic
    SOURCES
        ${GUBBINS_XR_PLATFORM}
        src/modules/xr/gubbins_xr.cpp
        src/modules/xr/gubbins_xr.h
        src/modules/xr/gubbins_xr_frame_wrapper.cpp
        src/modules/xr/gubbins_xr_frame_wrapper.h
        src/modules/xr/platform/display_clock.h
        src/modules/xr/xr_figures.cpp
        src/modules/xr/xr_figures.h
        src/modules/xr/xr_module.cpp
        src/modules/xr/xr_session.cpp
        src/modules/xr/xr_session.h
        src/modules/xr/xr_settings.cpp
        src/modules/xr/xr_settings.h
)
if(GUBBINS_MODULE_XR)
    # The headers alone: the loader is the engine's own.
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/extern/openxr-sdk/include/openxr/openxr.h")
        message(FATAL_ERROR
            "godotGubbins: the xr module needs the openxr-sdk submodule; run `git submodule update --init`, "
            "or configure with -DGUBBINS_MODULE_XR=OFF.")
    endif()
    target_include_directories(gubbins SYSTEM PRIVATE extern/openxr-sdk/include)
endif()
gubbins_write_module_list()

if(GUBBINS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests/native)
endif()
