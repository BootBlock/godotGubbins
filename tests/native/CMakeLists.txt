# The native unit tests: the engine-free logic of the core and the modules, run by CTest (`ctest --test-dir <build folder>`).
if(NOT EXISTS "${PROJECT_SOURCE_DIR}/extern/doctest/doctest/doctest.h")
    message(FATAL_ERROR
        "godotGubbins: the native tests need the doctest submodule; run `git submodule update --init`, "
        "or configure with -DGUBBINS_BUILD_TESTS=OFF.")
endif()

add_executable(
    gubbins_native_tests
    advisor_scene.h
    core_rewrite_rules.h
    child_program.h
    main.cpp
    fake_rate_reader.h
    remote_support.h
    scripted_metrics.h
    test_adapter_kind.cpp
    test_bands.cpp
    test_benchmark_frame_gate.cpp
    test_benchmark_judgement.cpp
    test_benchmark_messages.cpp
    test_benchmark_pace_watch.cpp
    test_benchmark_statistics.cpp
    test_bound_by.cpp
    test_capture_export.cpp
    test_capture_record.cpp
    test_card_flow.cpp
    test_change_journal.cpp
    test_experiment_texts.cpp
    test_child_engine.cpp
    test_clock_format.cpp
    test_counter_reading.cpp
    test_cpu_share.cpp
    test_drawn_window.cpp
    test_fixed_ring.cpp
    test_frame_budget.cpp
    test_frame_cap.cpp
    test_frame_queue.cpp
    test_frame_split.cpp
    test_frame_state.cpp
    test_expression.cpp
    test_gdscript_reader.cpp
    test_gpu_engine_instances.cpp
    test_graph_guides.cpp
    test_graph_lag.cpp
    test_graph_scale.cpp
    test_hardware_class.cpp
    test_headset_wiring.cpp
    test_heap_bytes.cpp
    test_hitch_detector.cpp
    test_hitch_log.cpp
    test_id_set.cpp
    test_idle_hook.cpp
    test_listener_list.cpp
    test_kept_row.cpp
    test_kept_screen_rate.cpp
    test_kernel_check.cpp
    test_log_tally.cpp
    test_measured_frame.cpp
    test_memory_reading.cpp
    test_module_registry.cpp
    test_pace.cpp
    test_palettes.cpp
    test_part_figures.cpp
    test_pass_run.cpp
    test_pass_table.cpp
    test_pass_window.cpp
    test_probe_counts.cpp
    test_proc_text.cpp
    test_prompt.cpp
    test_quad_layers.cpp
    test_quad_slots.cpp
    test_measuring_window.cpp
    test_pitwall_child_process.cpp
    test_pitwall_definitions.cpp
    test_pitwall_finder.cpp
    test_pitwall_guides.cpp
    test_pitwall_kept_watches.cpp
    test_pitwall_log_file.cpp
    test_pitwall_mcp.cpp
    test_pitwall_options.cpp
    test_pitwall_reply.cpp
    test_pitwall_run_comparison.cpp
    test_pitwall_schema.cpp
    test_pitwall_tools.cpp
    test_pitwall_wait_loops.cpp
    test_pitwall_work_meter.cpp
    test_rate_clock.cpp
    test_recent_map.cpp
    test_redactor.cpp
    test_refresh_spread.cpp
    test_secrets.cpp
    test_remote_desk.cpp
    test_remote_input_plan.cpp
    test_remote_pad.cpp
    test_remote_json.cpp
    test_remote_kept_runs.cpp
    test_remote_log_ring.cpp
    test_remote_message.cpp
    test_remote_node_text.cpp
    test_remote_picture.cpp
    test_remote_pause_hold.cpp
    test_remote_recorded_run.cpp
    test_remote_session_file.cpp
    test_remote_socket.cpp
    test_remote_system.cpp
    test_remote_token.cpp
    test_remote_value_record.cpp
    test_rolling_stats.cpp
    test_rule_engine.cpp
    test_scope_names.cpp
    test_scope_notes.cpp
    test_scope_totals.cpp
    test_run_stats.cpp
    test_load_order.cpp
    test_change_time.cpp
    test_reload_texts.cpp
    test_script_parts.cpp
    test_self_time.cpp
    test_static_read.cpp
    test_thread_places.cpp
    test_thread_scopes.cpp
    test_thread_work.cpp
    test_trigger_language.cpp
    test_turn_meter.cpp
    test_turn_pace.cpp
    test_value_summary.cpp
    test_log_matches.cpp
    test_budget_judge.cpp
    test_budget_run.cpp
    test_mark_key.cpp
    test_mark_run.cpp
    test_moment.cpp
    test_watch_events.cpp
    test_watch_plan.cpp
    test_watch_texts.cpp
    test_type_probe.cpp
    test_unused_limit.cpp
    test_value_format.cpp
    test_verdict.cpp
    test_worker_reading.cpp
    test_xr_frames.cpp
    test_xr_headset.cpp
)
# The readers of the platform: the counters', whose count of the heaps the tests read, the memory's and a thread's work.
target_sources(gubbins_native_tests PRIVATE "${PROJECT_SOURCE_DIR}/${GUBBINS_COUNTERS_PLATFORM}"
    "${PROJECT_SOURCE_DIR}/${GUBBINS_MEMORY_PLATFORM}" "${PROJECT_SOURCE_DIR}/src/core/platform/thread_work.cpp")
target_include_directories(gubbins_native_tests SYSTEM PRIVATE "${PROJECT_SOURCE_DIR}/extern/doctest")
target_link_libraries(
    gubbins_native_tests PRIVATE gubbins_logic gubbins_diagnose_logic gubbins_guide_logic gubbins_capture_logic
    gubbins_counters_logic gubbins_gpu_passes_logic gubbins_benchmark_logic gubbins_advisor_logic gubbins_remote_logic
    gubbins_pitwall_logic gubbins_xr_logic)
# doctest includes the standard headers rather than declaring parts of them itself, which MSVC's own string_view
# printing needs.
target_compile_definitions(gubbins_native_tests PRIVATE DOCTEST_CONFIG_USE_STD_HEADERS)
# The advisor's tests read the sample project's own advisor scenes and the shipped rewrite rules.
target_compile_definitions(
    gubbins_native_tests PRIVATE GUBBINS_PROJECT_DIR="${PROJECT_SOURCE_DIR}/project"
    GUBBINS_ADDON_DIR="${PROJECT_SOURCE_DIR}/addons/gubbins")
godot_native_cxx(gubbins_native_tests)
godot_native_warnings(gubbins_native_tests)

add_test(NAME gubbins_native_tests COMMAND gubbins_native_tests --no-intro --duration=false)

# A client of the link to a running game, for tools/remote_check.py.
add_executable(gubbins_remote_probe remote_probe.cpp)
target_link_libraries(gubbins_remote_probe PRIVATE gubbins_remote_logic)
godot_native_cxx(gubbins_remote_probe)
godot_native_warnings(gubbins_remote_probe)
