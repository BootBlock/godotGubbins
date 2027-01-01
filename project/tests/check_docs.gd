## The names in the documents: each class, and each member that a page writes after a class or after a variable of that
## class (one that an example gives a type, or makes with `new`), exists. The regressions it catches: a guide with a name that the library no longer has, and a class that no page
## names. tools/docs_check.py checks what needs no engine.
extends RefCounted

const Checks := preload("res://tests/checks.gd")
const FOLDERS: PackedStringArray = ["docs", "addons/gubbins/skills"]
const PREFIX := "Gubbins"
const THEME := "res://addons/gubbins/themes/ui_default.tres"
## What the suite makes for itself, so no page names it.
const INTERNAL: PackedStringArray = ["GubbinsChildEngine", "GubbinsExperimentGuard", "GubbinsRandomSeed", "GubbinsRemote", "GubbinsRewriteEvidence",
		"GubbinsRewritePromptBuilder", "GubbinsStaticRead", "GubbinsVerifySource", "GubbinsXRFrameWrapper"]
## Fewer pages than this means that the folder is not the repository.
const FEWEST_PAGES := 20
## The classes that are gone, which a page names to say so.
const GONE: PackedStringArray = ["GubbinsPalette"]


## The names of the theme's styles, which look like classes.
var _styles := PackedStringArray()


func run(checks: Checks, _tree: SceneTree) -> void:
	var root := ProjectSettings.globalize_path("res://").path_join("..").simplify_path()
	var pages := PackedStringArray([root.path_join("README.md")])
	for folder in FOLDERS:
		_add_pages(root.path_join(folder), pages)
	checks.expect(pages.size() >= FEWEST_PAGES, "the documents are there (%d pages)" % pages.size())
	var named := {}
	_styles = (load(THEME) as Theme).get_type_list()
	for page in pages:
		_check_page(checks, page.trim_prefix(root + "/"), FileAccess.get_file_as_string(page), named)
	for type in ClassDB.get_class_list():
		if type.begins_with(PREFIX) and not INTERNAL.has(type):
			checks.expect(named.has(type), "a page names the class %s" % type)


func _add_pages(folder: String, pages: PackedStringArray) -> void:
	for file in DirAccess.get_files_at(folder):
		if file.get_extension() == "md":
			pages.append(folder.path_join(file))
	for inner in DirAccess.get_directories_at(folder):
		_add_pages(folder.path_join(inner), pages)


func _check_page(checks: Checks, page: String, text: String, named: Dictionary) -> void:
	for found in RegEx.create_from_string("\\b(Gubbins[A-Z]\\w*)(?:\\.(\\w+))?").search_all(text):
		var type := found.get_string(1)
		# A style that is no class, or a pattern for several, such as GubbinsButton*.
		if not ClassDB.class_exists(type) and (_styles.has(type) or text.substr(found.get_end(1), 1) == "*"):
			continue
		if GONE.has(type):
			checks.expect(not ClassDB.class_exists(type), "%s: the class %s is gone, as the page says" % [page, type])
			continue
		named[type] = true
		if not _has_class(checks, page, type):
			continue
		if not found.get_string(2).is_empty():
			_check_member(checks, page, type, found.get_string(2))
	var declared := RegEx.create_from_string("\\b(\\w+)(?: := (Gubbins\\w+)\\.(?:new|get_shared|get_installed)\\(\\)\\s*\\n|: (Gubbins\\w+)\\b)")
	# A name counts to the end of its example.
	for block in RegEx.create_from_string("(?s)```gdscript.*?```").search_all(text):
		var code := block.get_string()
		for variable in declared.search_all(code):
			var type := variable.get_string(2) + variable.get_string(3)
			for use in RegEx.create_from_string("\\b%s\\.(\\w+)" % variable.get_string(1)).search_all(code):
				_check_member(checks, page, type, use.get_string(1))


func _has_class(checks: Checks, page: String, type: String) -> bool:
	var exists := ClassDB.class_exists(type)
	checks.expect(exists, "%s: the class %s exists" % [page, type])
	return exists


func _check_member(checks: Checks, page: String, type: String, member: String) -> void:
	# C# writes the same name in another way, such as GetFrameCount.
	member = member if member == member.to_upper() else member.to_snake_case()
	var exists := member == "new" or ClassDB.class_has_method(type, member) or ClassDB.class_has_signal(type, member) or \
			ClassDB.class_has_integer_constant(type, member) or ClassDB.class_has_enum(type, member) or \
			ClassDB.class_get_property_list(type).any(func(property: Dictionary) -> bool: return property.name == member)
	checks.expect(exists, "%s: %s has %s" % [page, type, member])
