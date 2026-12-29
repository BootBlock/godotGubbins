## Hears each script error of a run of checks. The engine then leaves the function, so all checks below that line would be
## missing without a word.
extends Logger

var _lock := Mutex.new()
var _found := PackedStringArray()


func _log_error(_function: String, file: String, line: int, code: String, rationale: String, _editor_notify: bool, error_type: int,
		_script_backtraces: Array[ScriptBacktrace]) -> void:
	if error_type != ERROR_TYPE_SCRIPT:
		return
	_lock.lock()
	_found.append("%s:%d stopped: %s" % [file, line, rationale if not rationale.is_empty() else code])
	_lock.unlock()


## The errors since the last call.
func take() -> PackedStringArray:
	_lock.lock()
	var found := _found
	_found = PackedStringArray()
	_lock.unlock()
	return found
