#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "../src/lexer/Lexer.h"
#include "../src/lexer/Token.h"

#ifndef SAMPLES_DIR
#define SAMPLES_DIR "samples"
#endif

using namespace imp;

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool condition, const std::string& description) {
    g_checks++;
    if (!condition) {
        g_failures++;
        std::fprintf(stderr, "FAIL: %s\n", description.c_str());
    }
}

void expectKinds(const std::string& source, std::vector<TokenKind> expected,
                  const std::string& caseName) {
    Lexer lexer(source);
    std::vector<Token> tokens = lexer.tokenize();

    expected.push_back(TokenKind::Eof);

    check(tokens.size() == expected.size(),
          caseName + ": token count " + std::to_string(tokens.size()) +
              " (expected " + std::to_string(expected.size()) + ")");

    size_t n = std::min(tokens.size(), expected.size());
    for (size_t i = 0; i < n; i++) {
        if (tokens[i].kind != expected[i]) {
            check(false, caseName + ": token[" + std::to_string(i) + "] = " +
                             tokenKindToString(tokens[i].kind) + " (expected " +
                             tokenKindToString(expected[i]) + ")");
        }
    }
}

std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void testKeywordsVsIdentifiers() {
    expectKinds("var x is true", {TokenKind::KwVar, TokenKind::Identifier,
                                   TokenKind::KwIs, TokenKind::KwTrue},
                "keywords vs identifiers");
    expectKinds("var integerValue is 1",
                {TokenKind::KwVar, TokenKind::Identifier, TokenKind::KwIs,
                 TokenKind::IntegerLiteral},
                "keyword-prefixed identifier");
}

void testIntegerAndRealLiterals() {
    Lexer lexer("42 3.14 0.0");
    auto tokens = lexer.tokenize();
    check(tokens[0].kind == TokenKind::IntegerLiteral && tokens[0].intValue == 42,
          "integer literal value");
    check(tokens[1].kind == TokenKind::RealLiteral && tokens[1].realValue == 3.14,
          "real literal value");
    check(tokens[2].kind == TokenKind::RealLiteral && tokens[2].realValue == 0.0,
          "real literal 0.0");
}

void testDotVsRangeVsReal() {
    expectKinds("1..10",
                {TokenKind::IntegerLiteral, TokenKind::DotDot, TokenKind::IntegerLiteral},
                "range operator between two integers");
    expectKinds("1.5", {TokenKind::RealLiteral}, "real literal");
    expectKinds("arr.size", {TokenKind::Identifier, TokenKind::Dot, TokenKind::Identifier},
                "dotted attribute access");
    expectKinds(
        "1 .. arr.size",
        {TokenKind::IntegerLiteral, TokenKind::DotDot, TokenKind::Identifier,
         TokenKind::Dot, TokenKind::Identifier},
        "range immediately followed by dotted access");
}

void testOperators() {
    expectKinds(":= : , . .. ( ) [ ] + - * / % < <= > >= = /= =>",
                {TokenKind::Assign, TokenKind::Colon, TokenKind::Comma, TokenKind::Dot,
                 TokenKind::DotDot, TokenKind::LParen, TokenKind::RParen,
                 TokenKind::LBracket, TokenKind::RBracket, TokenKind::Plus,
                 TokenKind::Minus, TokenKind::Star, TokenKind::Slash, TokenKind::Percent,
                 TokenKind::Less, TokenKind::LessEq, TokenKind::Greater,
                 TokenKind::GreaterEq, TokenKind::Equal, TokenKind::NotEqual,
                 TokenKind::Arrow},
                "all operators/delimiters");
}

void testCommentsAndNewlines() {
    expectKinds("var x is 1 // comment\nvar y is 2",
                {TokenKind::KwVar, TokenKind::Identifier, TokenKind::KwIs,
                 TokenKind::IntegerLiteral, TokenKind::Newline, TokenKind::KwVar,
                 TokenKind::Identifier, TokenKind::KwIs, TokenKind::IntegerLiteral},
                "line comment followed by newline");
}

void testUnexpectedCharacterThrows() {
    bool threw = false;
    try {
        Lexer lexer("var x is @");
        lexer.tokenize();
    } catch (const LexerError&) {
        threw = true;
    }
    check(threw, "unexpected character raises LexerError");
}

bool throwsLexerError(const std::string& source) {
    try {
        Lexer lexer(source);
        lexer.tokenize();
    } catch (const LexerError&) {
        return true;
    }
    return false;
}

void testMalformedNumbersThrow() {
    // Before: std::stoll threw std::out_of_range and crashed the tool.
    check(throwsLexerError("var x is 99999999999999999999999"),
          "integer literal too large raises LexerError (not out_of_range)");
    check(throwsLexerError("var x is 123abc"), "digits glued to letters raise LexerError");
    check(throwsLexerError("var x is 1.5x"), "real glued to letters raises LexerError");
    check(throwsLexerError("var x is 1 \xD0\xB9"), "non-ASCII byte raises LexerError");
    check(!throwsLexerError("// comment with non-ASCII: \xD0\xB9\nvar x is 1"),
          "non-ASCII inside a comment is fine");
}

void testAllSampleProgramsTokenizeCleanly() {
    static const char* files[] = {
        "01_routine_call_print.imp",
        "02_variables_type_inference.imp",
        "03_expression_bodied_routine.imp",
        "04_if_else_return.imp",
        "05_while_loop.imp",
        "06_for_loop_range_reverse.imp",
        "07_record_dotted_access.imp",
        "08_array_1based_indexing.imp",
        "09_for_loop_over_array.imp",
        "10_forward_declaration_mutual_recursion.imp",
        "11_boolean_operators_extended_not.imp",
        "12_assignment_conversion_table.imp",
        "13_reference_semantics_user_types.imp",
        "14_sizeless_array_parameter.imp",
        "15_recursion_factorial.imp",
        "16_nested_records.imp",
        "17_array_of_records.imp",
        "18_structures_as_parameters.imp",
        "demo_lexer_highlights.imp",
    };

    for (const char* name : files) {
        std::string path = std::string(SAMPLES_DIR) + "/" + name;
        std::string source = readFile(path);
        check(!source.empty(), std::string("sample file readable: ") + path);
        if (source.empty()) continue;

        try {
            Lexer lexer(source);
            std::vector<Token> tokens = lexer.tokenize();
            check(!tokens.empty() && tokens.back().kind == TokenKind::Eof,
                  std::string(name) + ": ends with Eof");
        } catch (const LexerError& e) {
            check(false, std::string(name) + ": threw LexerError: " + e.what());
        }
    }
}

}

int main() {
    testKeywordsVsIdentifiers();
    testIntegerAndRealLiterals();
    testDotVsRangeVsReal();
    testOperators();
    testCommentsAndNewlines();
    testUnexpectedCharacterThrows();
    testMalformedNumbersThrow();
    testAllSampleProgramsTokenizeCleanly();

    std::printf("%d/%d checks passed\n", g_checks - g_failures, g_checks);
    return g_failures == 0 ? 0 : 1;
}
