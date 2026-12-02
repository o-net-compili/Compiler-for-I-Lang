#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "../lexer/Lexer.h"
#include "../parser/AstPrinter.h"
#include "../parser/Parser.h"

using namespace imp;

namespace {

std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot open file: " + path);
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s <source.imp>\n", argv[0]);
        return 2;
    }

    std::string source;
    try {
        source = readFile(argv[1]);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }

    try {
        Lexer lexer(source);
        Parser parser(lexer.tokenize());
        Program program = parser.parseProgram();
        printProgram(program, std::cout);
    } catch (const LexerError& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    } catch (const ParserError& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "internal error: %s\n", e.what());
        return 1;
    }

    return 0;
}
