## Counts what a running game holds: the elements of each list that a script variable leads to, the children of each node,
## and the nodes that are in no tree. watch_memory.gd compares the counts of several moments.
extends RefCounted

## Keys of an answer. `LISTS` has, for each list that is not empty, its place (such as "/root/Main.waves") with its count and
## its variable. `LOST` has the kind of a node with how many are in no tree.
const LISTS := &"lists"
const LOST := &"lost"
const MOST_DEEP := 6
## As many elements of one list are looked into, and as many objects in all.
const MOST_ELEMENTS := 20_000
const MOST_OBJECTS := 200_000

## Whether a limit left something out of an answer.
var was_cut := false

var _lists := {}
var _seen := {}
## The names of the script variables of each script: its own, then its static ones.
var _variables := {}
var _static := RegEx.create_from_string("(?m)^static var (\\w+)")


## Counts all that is under `top`, in the nodes without a tree, and in the static variables of the loaded scripts.
func read(top: Node) -> Dictionary:
	_lists = {}
	_seen = {}
	_read_node(top, "/" + top.name)
	var lost := {}
	for id in Node.get_orphan_node_ids():
		var node := instance_from_id(id) as Node
		if node == null:
			continue
		var kind := _kind_of(node)
		lost[kind] = lost.get(kind, 0) + 1
	for known: Dictionary in ProjectSettings.get_global_class_list():
		if ResourceLoader.has_cached(known["path"]):
			_read_static(load(known["path"]))
	var lists := _lists
	_lists = {}
	_seen = {}
	return {LISTS: lists, LOST: lost}


## `place` is the path of `node`. `Node.get_path` keeps its answer in the node, which changes the memory of the game.
func _read_node(node: Node, place: String) -> void:
	if node.get_child_count() > 0:
		_lists[place + " children"] = [node.get_child_count(), "children of a " + _kind_of(node)]
	_read_object(node, place, 0)
	for child in node.get_children():
		_read_node(child, "%s/%s" % [place, child.name])


func _read_object(object: Object, place: String, depth: int) -> void:
	var script := object.get_script() as Script
	if script == null or object == self or _seen.has(object.get_instance_id()):
		return
	if _seen.size() >= MOST_OBJECTS:
		was_cut = true
		return
	_seen[object.get_instance_id()] = true
	_read_static(script)
	for variable: String in _variables_of(script):
		_read_value(object.get(variable), place + "." + variable, _name_of(script) + "." + variable, depth)


func _read_static(script: Script) -> void:
	while script != null and not _seen.has(script.get_instance_id()):
		_seen[script.get_instance_id()] = true
		for found in _static.search_all(script.source_code):
			var variable := found.get_string(1)
			_read_value(script.get(variable), script.resource_path + "." + variable, "%s.%s (static)" % [_name_of(script), variable], 0)
		script = script.get_base_script()


func _read_value(value: Variant, place: String, variable: String, depth: int) -> void:
	var type := typeof(value)
	if type == TYPE_OBJECT:
		# A node of the tree is read in its own turn.
		if is_instance_valid(value) and not (value is Node and value.is_inside_tree()) and depth < MOST_DEEP:
			_read_object(value, place, depth + 1)
		return
	if type < TYPE_DICTIONARY:
		return
	if value.is_empty():
		return
	_lists[place] = [value.size(), variable]
	if type > TYPE_ARRAY or depth >= MOST_DEEP or not _can_hold_more(value):
		return
	if value.size() > MOST_ELEMENTS:
		was_cut = true
	var read := 0
	for key: Variant in (value if type == TYPE_DICTIONARY else range(mini(value.size(), MOST_ELEMENTS))):
		read += 1
		if read > MOST_ELEMENTS:
			break
		var element: Variant = value[key]
		if typeof(element) >= TYPE_OBJECT:
			_read_value(element, "%s[%s]" % [place, key], variable + "[...]", depth + 1)


## Whether the elements can be lists or objects. One of a type such as int holds nothing.
func _can_hold_more(list: Variant) -> bool:
	if list is Dictionary:
		return not list.is_typed_value() or list.get_typed_value_builtin() >= TYPE_OBJECT
	return not list.is_typed() or list.get_typed_builtin() >= TYPE_OBJECT


func _variables_of(script: Script) -> PackedStringArray:
	if not _variables.has(script):
		var names := PackedStringArray()
		for property in script.get_script_property_list():
			if property["usage"] & PROPERTY_USAGE_SCRIPT_VARIABLE:
				names.append(property["name"])
		_variables[script] = names
	return _variables[script]


func _name_of(script: Script) -> String:
	return script.resource_path.get_file() if not script.resource_path.is_empty() else "a script without a file"


func _kind_of(node: Node) -> String:
	var script := node.get_script() as Script
	return node.get_class() if script == null else "%s (%s)" % [node.get_class(), _name_of(script)]
