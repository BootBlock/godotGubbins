#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "modules/advisor/logic/gdscript_reader.h"

namespace gubbins::advisor {

/// Asks the engine's own analyser for the types of a script's operands.
///
/// No public call gives a type from inside a function, but the analyser names the type of a value that does not fit the
/// variable it is given to. So the copy of the script gives each operand to a variable of a type that nothing converts
/// to, before the statement that the operand is in, and the errors say the types. The variable's name says which operand
/// an error is about.
///
/// The copy always holds one value whose type is known. It makes sure that the copy never runs, since the engine
/// compiles no script with an error, and it is the check of the answers: without its right answer, no type is known.
/// An operand that the analyser has no sure type for gives no error, so it is not known either.
class TypeProbe {
public:
	/// What `ask` gives for an operand that the copy cannot hold.
	static constexpr std::uint32_t NOT_ASKED = 0;

	/// `text` is the reading of `source`; both must outlive this.
	TypeProbe(std::string_view source, const ScriptText &text);

	/// Asks for the type of the tokens from `first` up to `end`, an operand of the statement `statement`. The number says
	/// which operand it is, or `NOT_ASKED`: outside a function, in a lambda or a pattern of a `match`, where it holds an
	/// `await`, and in a script that did not read whole.
	std::uint32_t ask(std::uint32_t statement, std::uint32_t first, std::uint32_t end);

	/// The copy of the script with every operand asked for, or an empty text where there is none.
	std::string copy() const;

	/// Reads one error of the analysis. One about anything else is left out.
	void hear(std::string_view message);

	/// Whether the value of a known type had its right answer.
	bool is_sure() const { return answers_.front() == KNOWN_TYPE; }
	/// The type of the operand `asked`, in the analyser's words ("PackedVector3Array", "Array[int]"), or an empty text
	/// where it is not known.
	std::string_view type_of(std::uint32_t asked) const;

private:
	/// The type of the value that every copy holds.
	static constexpr std::string_view KNOWN_TYPE = "int";

	struct Question {
		/// Where in the source its line goes, and the operand's text.
		std::size_t at = 0;
		std::string_view operand;
		std::uint32_t number = NOT_ASKED;
	};

	bool can_hold(std::uint32_t statement, std::uint32_t first, std::uint32_t end) const;
	/// The statement before which the operands of `statement` are asked for: itself, or for an `elif` the `if` it is of,
	/// which has the same names. A line between the two would part them.
	std::uint32_t line_for(std::uint32_t statement) const;
	std::size_t place_of(const Token &token) const;

	std::string_view source_;
	const ScriptText &text_;
	std::vector<Question> questions_;
	std::map<std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>, std::uint32_t> known_;
	/// By number, the known value's first. Two answers that differ leave neither.
	std::vector<std::string> answers_;
};

} // namespace gubbins::advisor
