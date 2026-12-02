cmake_minimum_required(VERSION 3.16)
project(ImperativeLanguageCompiler CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra)
endif()
if(MINGW)
    add_link_options(-static)
endif()

# --- lexer library --------------------------------------------------------
add_library(lexer
    src/lexer/Token.cpp
    src/lexer/Token.h
    src/lexer/Keywords.h
    src/lexer/Lexer.h
    src/lexer/Lexer.cpp
)
target_include_directories(lexer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

# --- parser library ---------------------------------------------------------
add_library(parser
    src/parser/Ast.h
    src/parser/Ast.cpp
    src/parser/AstPrinter.h
    src/parser/AstPrinter.cpp
    src/parser/Parser.h
    src/parser/Parser.cpp
)
target_include_directories(parser PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(parser PUBLIC lexer)

# --- analyzer library -------------------------------------------------------
add_library(analyzer
    src/analyzer/SemanticAnalyzer.h
    src/analyzer/SemanticAnalyzer.cpp
)
target_include_directories(analyzer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(analyzer PUBLIC parser)

# --- tests -------------------------------------------------------------------
enable_testing()

add_executable(lexer_tests tests/lexer_tests.cpp)
target_link_libraries(lexer_tests PRIVATE lexer)
target_compile_definitions(lexer_tests PRIVATE
    SAMPLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/samples")

add_test(NAME lexer_tests COMMAND lexer_tests)

add_executable(parser_tests tests/parser_tests.cpp)
target_link_libraries(parser_tests PRIVATE parser)
target_compile_definitions(parser_tests PRIVATE
    SAMPLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/samples")

add_test(NAME parser_tests COMMAND parser_tests)

# --- CLI demo tools ----------------------------------------------------------
add_executable(dump_tokens src/tools/dump_tokens.cpp)
target_link_libraries(dump_tokens PRIVATE lexer)

add_executable(dump_ast src/tools/dump_ast.cpp)
target_link_libraries(dump_ast PRIVATE parser)

add_executable(analyze src/tools/analyze.cpp)
target_link_libraries(analyze PRIVATE analyzer)

add_library(codegen src/codegen/WasmGenerator.cpp src/codegen/WasmGenerator.h src/codegen/WasmBinary.h)
target_include_directories(codegen PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(codegen PUBLIC parser)

add_executable(imp_compile src/tools/compile.cpp)
target_link_libraries(imp_compile PRIVATE codegen analyzer)

find_program(NODE_EXECUTABLE node)
if(NODE_EXECUTABLE)
    add_test(NAME codegen_tests COMMAND ${NODE_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/codegen_tests.js $<TARGET_FILE:imp_compile>)
endif()
