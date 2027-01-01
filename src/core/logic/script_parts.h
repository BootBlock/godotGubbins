#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace gubbins::logic {

/// A statement at the left edge of a GDScript file, with all that belongs to it: a function, a variable, an inner class.
struct ScriptPart {
	enum class Kind : unsigned char { VARIABLE, FUNCTION, CLASS, OTHER };
	Kind kind = Kind::OTHER;
	/// Empty for OTHER.
	std::string name;
	std::string text;
	/// Of a variable: what its type comes from. That is the type that it names, or else the value that gives it.
	std::string type;
	bool has_lambda = false;
};

/// The parts of `code`, without comments and empty lines at their ends.
std::vector<ScriptPart> script_parts(std::string_view code);

/// What objects that exist lose for ever where `before` is loaded again as `after`. The engine tells nobody in advance.
struct ScriptLoss {
	/// The functions, variables and classes with a lambda whose text changed. Such a lambda can be dead on its signal.
	std::vector<std::string> lambdas;
	/// Variables that are new, so that they begin empty.
	std::vector<std::string> new_variables;
	/// Variables that are gone or get another type, so that their values are lost.
	std::vector<std::string> lost_variables;

	bool operator==(const ScriptLoss &) const = default;
};
ScriptLoss script_loss(std::string_view before, std::string_view after);

/// Whether `code` starts threads or gives work to those of the engine.
bool starts_threads(std::string_view code);

/// Whether `code` names `word`, outside of its texts and comments.
bool names_word(std::string_view code, std::string_view word);

} // namespace gubbins::logic
