## A theme that no eye misses: every item of every type that Godot or the suite knows, each with a value that no real
## theme has. A check puts it round a view, so that an item which the view takes from outside is seen at once.
extends RefCounted

const COLOUR := Color(0.91, 0.02, 0.73, 0.99)
const NUMBER := 47
const SUITE := "res://addons/gubbins/themes/ui_default.tres"

var theme := Theme.new()
var font := FontVariation.new()
var icon := GradientTexture2D.new()
var box := StyleBoxFlat.new()


func _init() -> void:
	font.base_font = ThemeDB.fallback_font
	font.spacing_glyph = 9
	icon.width = NUMBER
	icon.height = NUMBER
	box.bg_color = COLOUR
	box.set_content_margin_all(NUMBER)
	theme.default_font = font
	theme.default_font_size = NUMBER
	theme.default_base_scale = 3.0
	for source: Theme in [ThemeDB.get_default_theme(), load(SUITE)]:
		for data in Theme.DATA_TYPE_MAX:
			for type in source.get_theme_item_type_list(data):
				for name in source.get_theme_item_list(data, type):
					theme.set_theme_item(data, name, type, value_of(data))


## The loud value of the kind of item `data`.
func value_of(data: Theme.DataType) -> Variant:
	match data:
		Theme.DATA_TYPE_COLOR:
			return COLOUR
		Theme.DATA_TYPE_FONT:
			return font
		Theme.DATA_TYPE_ICON:
			return icon
		Theme.DATA_TYPE_STYLEBOX:
			return box
	return NUMBER


## The items that `node`, or a node in it, takes from this theme, as `Type/kind/name`, each once.
func leaks_of(node: Node) -> PackedStringArray:
	var found := {}
	_find_leaks(node, found)
	var names := PackedStringArray(found.keys())
	names.sort()
	return names


func _find_leaks(node: Node, found: Dictionary) -> void:
	if node is Control or node is Window:
		if node.get_theme_default_font() == font or node.get_theme_default_font_size() == NUMBER or \
				node.get_theme_default_base_scale() == theme.default_base_scale:
			found["%s/default" % node.get_class()] = true
		var type := node.get_class()
		while not type.is_empty() and type != "Node":
			for data in Theme.DATA_TYPE_MAX:
				for name in theme.get_theme_item_list(data, type):
					if _is_loud(node, data, name):
						found["%s/%s/%s" % [type, KINDS[data], name]] = true
			type = ClassDB.get_parent_class(type)
	for child in node.get_children(true):
		_find_leaks(child, found)


const KINDS: PackedStringArray = ["colors", "constants", "fonts", "font_sizes", "icons", "styles"]


func _is_loud(node: Node, data: int, name: StringName) -> bool:
	match data:
		Theme.DATA_TYPE_COLOR:
			return node.get_theme_color(name) == COLOUR
		Theme.DATA_TYPE_CONSTANT:
			return node.get_theme_constant(name) == NUMBER
		Theme.DATA_TYPE_FONT:
			return node.get_theme_font(name) == font
		Theme.DATA_TYPE_FONT_SIZE:
			return node.get_theme_font_size(name) == NUMBER
		Theme.DATA_TYPE_ICON:
			return node.get_theme_icon(name) == icon
	return node.get_theme_stylebox(name) == box
