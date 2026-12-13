## The library itself: its version is the repository's, and it knows whether it is the build its package recorded.
extends RefCounted

const Checks := preload("res://tests/checks.gd")


func run(checks: Checks, _tree: SceneTree) -> void:
	var version_path := ProjectSettings.globalize_path("res://").path_join("../VERSION").simplify_path()
	var expected := FileAccess.get_file_as_string(version_path).strip_edges()
	checks.expect(not expected.is_empty(), "the repository's VERSION file could not be read")
	checks.expect_eq(GubbinsInfo.get_version(), expected, "GubbinsInfo.get_version() is the VERSION file's")

	var expect_stale := OS.get_cmdline_user_args().has("--expect-stale")
	var status := GubbinsInfo.get_library_status()
	if expect_stale:
		checks.expect_eq(status, GubbinsInfo.LIBRARY_STALE, "a library whose recorded hash differs reports stale")
	else:
		checks.expect_eq(status, GubbinsInfo.LIBRARY_CURRENT, "the staged library reports current")
