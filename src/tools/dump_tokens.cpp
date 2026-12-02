#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "../lexer/Lexer.h"
#include "../lexer/Token.h"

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

    std::printf("%-5s %-5s  %-16s  %s\n", "LINE", "COL", "KIND", "LEXEME / VALUE");
    std::printf("--------------------------------------------------------------\n");

    Lexer lexer(source);
    try {
        for (;;) {
            Token t = lexer.nextToken();

            std::string extra = t.lexeme;
            switch (t.kind) {
                case TokenKind::IntegerLiteral:
                    extra += "   (int = " + std::to_string(t.intValue) + ")";
                    break;
                case TokenKind::RealLiteral:
                    extra += "   (real = " + std::to_string(t.realValue) + ")";
                    break;
                case TokenKind::Newline:
                    extra = "\\n";
                    break;
                default:
                    break;
            }

            std::printf("%-5d %-5d  %-16s  %s\n", t.line, t.column,
                         tokenKindToString(t.kind), extra.c_str());

            if (t.kind == TokenKind::Eof) break;
        }
    } catch (const LexerError& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "internal error: %s\n", e.what());
        return 1;
    }

    return 0;
}
