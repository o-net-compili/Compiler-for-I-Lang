#pragma once

#include <ostream>

#include "Ast.h"

namespace imp {

// Prints an indented tree view of a Program, one node per line. Used by
// the `dump_ast` demo tool (mirrors `dump_tokens` for the lexer) and by
// the parser tests to eyeball a tree without a debugger.
void printProgram(const Program& program, std::ostream& out);

}
