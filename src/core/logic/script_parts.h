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
	/// Of a class: its first line with its comment, and its statements with their own left edge.
	std::string head;
	std::string body;
	bool has_lambda = false;
	bool is_static = false;
};

/// The parts of `code`, without comments and empty lines at their ends.
std::vector<ScriptPart> script_parts(std::string_view code);

/// What changes for objects that exist where `before` is loaded again as `after`. The engine tells nobody in advance. The
/// names in an inner class have that of the class before them ("Mast.height").
struct ScriptLoss {
	/// The functions, variables and classes with a lambda whose text changed. Such a lambda can be dead on its signal.
	std::vector<std::string> lambdas;
	/// Variables that are new, so that they begin empty.
	std::vector<std::string> new_variables;
	/// Variables that are gone or get another type, so that their values are lost.
	std::vector<std::string> lost_variables;
	/// Functions that are gone. A signal that is connected to one calls nothing. They come back with the old code.
	std::vector<std::string> lost_functions;
	/// Whether the script, or an inner class of both texts, extends something else. Its objects cannot follow that.
	bool changes_base = false;

	bool operator==(const ScriptLoss &) const = default;
};
ScriptLoss script_loss(std::string_view before, std::string_view after);

/// The functions of `code` that can wait in an `await`.
std::vector<std::string> waiting_functions(std::string_view code);

/// Whether `code` has a static variable.
bool has_static_variable(std::string_view code);

/// Whether `code` starts threads or gives work to those of the engine.
bool starts_threads(std::string_view code);

/// Whether `code` names `word`, outside of its texts and comments.
bool names_word(std::string_view code, std::string_view word);

} // namespace gubbins::logic
