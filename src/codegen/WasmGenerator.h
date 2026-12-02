#pragma once

#include <cstdint>
#include <vector>

#include "parser/Ast.h"

namespace imp {

// Resolve backend types and lower every supported AST node to a binary module.
// Throws std::runtime_error with a source position if lowering is impossible.
std::vector<std::uint8_t> generateWasm(const Program &program);

} // namespace imp
