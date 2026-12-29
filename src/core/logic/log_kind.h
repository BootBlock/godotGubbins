#pragma once

#include <cstdint>

namespace gubbins::logic {

enum class LogKind : std::uint8_t {
	OUTPUT,
	WARNING,
	ENGINE_ERROR, ///< An error of the engine, of `push_error`, or a line of `printerr`.
	SCRIPT_ERROR,
	SHADER_ERROR,
};

/// The word for `kind` in a text: "output", "warning", "error", "script error" or "shader error".
constexpr const char *log_kind_name(LogKind kind) {
	switch (kind) {
		case LogKind::OUTPUT:
			return "output";
		case LogKind::WARNING:
			return "warning";
		case LogKind::ENGINE_ERROR:
			return "error";
		case LogKind::SCRIPT_ERROR:
			return "script error";
		case LogKind::SHADER_ERROR:
			return "shader error";
	}
	return "";
}

} // namespace gubbins::logic
