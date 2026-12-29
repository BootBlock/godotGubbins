## Counts what a running game holds: the elements of each list that a script variable leads to, the children of each node,
## and the nodes that are in no tree. watch_memory.gd compares the counts of several moments.
extends RefCounted

## Keys of an answer. `LISTS` has, for each list that is not empty, its place (such as "/root/Main.waves") with its count and
## its variable. `LOST` has the kind of a node with how many are in no tree.
const LISTS := &"lists"
const LOST := &"lost"
const MOST_DEEP := 12
## As many elements are looked into in one list, and in all. Lists that hold each other would never end.
const MOST_ELEMENTS := 20_000
const MOST_IN_ALL := 100_000

## Whether a limit left something out of an answer.
var was_cut := false

var _lists := {}
var _seen := {}
var _read_so_far := 0
## What is still to be read into, as [value, place, variable, depth]. The least deep comes first, so a limit cuts the deepest.
var _waiting: Array[Array] = []
## The names of the script variables of each script: its own, then its static ones.
var _variables := {}
var _static := RegEx.create_from_string("(?m)^static var (\\w+)")


## Counts all that is under `top`, in the nodes without a tree, and in the static variables of the loaded scripts.
func read(top: Node) -> Dictionary:
	_lists = {}
	_seen = {}
	_read_so_far = 0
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
	_read_waiting()
	var lists := _lists
	_lists = {}
	_seen = {}
	_waiting = []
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


## Counts a list at once, and puts what can hold more lists in the row of `_waiting`.
func _read_value(value: Variant, place: String, variable: String, depth: int) -> void:
	var type := typeof(value)
	if type == TYPE_OBJECT:
		# A node of the tree is read in its own turn.
		if not is_instance_valid(value) or value is Node and value.is_inside_tree() or value.get_script() == null \
				or _seen.has(value.get_instance_id()):
			return
	elif type < TYPE_DICTIONARY or value.is_empty():
		return
	else:
		_lists[place] = [value.size(), variable]
		if type > TYPE_ARRAY or not _can_hold_more(value):
			return
	if depth < MOST_DEEP:
		_waiting.append([value, place, variable, depth])
	else:
		was_cut = true


func _read_waiting() -> void:
	var at := 0
	while at < _waiting.size():
		var next := _waiting[at]
		_waiting[at] = [] # Its memory is not needed any more.
		at += 1
		if typeof(next[0]) == TYPE_OBJECT:
			_read_object(next[0], next[1], next[3] + 1)
		else:
			_read_elements(next[0], next[1], next[2], next[3] + 1)
		if _read_so_far > MOST_IN_ALL:
			was_cut = true
			return


func _read_elements(list: Variant, place: String, variable: String, depth: int) -> void:
	var read := 0
	for key: Variant in (list if list is Dictionary else range(list.size())):
		if read == MOST_ELEMENTS:
			was_cut = true
			return
		read += 1
		_read_so_far += 1
		var element: Variant = list[key]
		if typeof(element) >= TYPE_OBJECT:
			_read_value(element, "%s[%s]" % [place, key], variable + "[...]", depth)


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
