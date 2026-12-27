#pragma once

#include "core/logic/gdscript_reader.h"

namespace gubbins::advisor {

// The script reader's names, which nearly every line of the static read uses.
using logic::closes_bracket;
using logic::ends_operand;
using logic::NO_STATEMENT;
using logic::opens_bracket;
using logic::opens_lambda;
using logic::read_gdscript;
using logic::ScriptText;
using logic::Statement;
using logic::statement_head;
using logic::string_content;
using logic::Token;
using logic::TokenKind;

} // namespace gubbins::advisor
