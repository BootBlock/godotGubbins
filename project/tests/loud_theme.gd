## A theme that no eye misses: every item of every type that Godot or the suite knows, each with a value that no real
## theme has. A check puts it round a view, so that an item which the view takes from outside is seen at once.
extends RefCounted

const COLOUR := Color(0.91, 0.02, 0.73, 0.99)
const NUMBER := 47
## The items that a control asks for, but that the engine's own theme does not have (from the engine's source, 4.8).
const OPTIONAL := {
	"Button/styles": ["normal_mirrored", "pressed_mirrored", "hover_mirrored", "hover_pressed",
			"hover_pressed_mirrored", "disabled_mirrored"],
	"Button/icons": ["icon"],
	"Button/constants": ["line_spacing"],
	"AcceptDialog/constants": ["buttons_min_width", "buttons_min_height"],
	"Label/constants": ["paragraph_spacing", "font_shadow_offset"],
	"LinkButton/colors": ["font_hover_pressed_color", "font_disabled_color"],
	"BaseButton/constants": ["click_margin"],
	"ScrollContainer/constants": ["scrollbar_h_separation", "scrollbar_v_separation"],
	"ScrollBar/constants": ["icon_max_size"],
	"Control/sounds": ["focus"],
	"PopupMenu/sounds": ["item_hovered_sound", "item_activated_sound", "item_activated_disabled_sound"],
	"TextEdit/sounds": ["focus_sound", "caret_moved_sound", "caret_move_rejected_sound", "text_changed_sound",
			"text_change_rejected_sound"],
	"LineEdit/sounds": ["focus_sound", "caret_moved_sound", "caret_move_rejected_sound", "text_submitted_sound",
			"text_changed_sound", "text_change_rejected_sound"],
	"BaseButton/sounds": ["focus_sound", "hover_sound", "pressed_sound", "pressed_disabled_sound"],
	"ScrollBar/sounds": ["drag_started_sound", "drag_ended_sound", "value_changed_sound",
			"value_change_rejected_sound"],
}
const KINDS: PackedStringArray = ["colors", "constants", "fonts", "font_sizes", "icons", "styles", "sounds"]
const SUITE := "res://addons/gubbins/themes/ui_default.tres"

var theme := Theme.new()
var font := FontVariation.new()
var icon := GradientTexture2D.new()
var box := StyleBoxFlat.new()
var sound := AudioStreamWAV.new()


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
	for key: String in OPTIONAL:
		var data := KINDS.find(key.get_slice("/", 1)) as Theme.DataType
		for name: String in OPTIONAL[key]:
			theme.set_theme_item(data, name, key.get_slice("/", 0), value_of(data))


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
		Theme.DATA_TYPE_SOUND:
			return sound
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
		Theme.DATA_TYPE_SOUND:
			return node.get_theme_sound(name) == sound
	return node.get_theme_stylebox(name) == box
