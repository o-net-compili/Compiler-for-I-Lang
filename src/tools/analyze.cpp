#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "../analyzer/SemanticAnalyzer.h"
#include "../lexer/Lexer.h"
#include "../parser/AstPrinter.h"
#include "../parser/Parser.h"

using namespace imp;

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <input_file> [--no-optimize]\n";
        std::cerr << "  Performs semantic analysis on an Imperative Language source file.\n";
        std::cerr << "  Use --no-optimize to disable optimizations.\n";
        return 1;
    }

    std::string filename = argv[1];
    bool enableOptimizations = true;

    if (argc >= 3 && std::string(argv[2]) == "--no-optimize") {
        enableOptimizations = false;
    }

    std::ifstream file(filename);
    if (!file) {
        std::cerr << "Error: Could not open file '" << filename << "'\n";
        return 1;
    }

    std::ostringstream buffer;
    buffer << file.rdbuf();
    std::string source = buffer.str();

    try {
        // Lexical analysis
        Lexer lexer(source);
        std::vector<Token> tokens = lexer.tokenize();

        std::cout << "=== Lexical Analysis ===\n";
        std::cout << "Tokens: " << tokens.size() << "\n\n";

        // Parsing
        Parser parser(std::move(tokens));
        Program program = parser.parseProgram();

        std::cout << "=== Syntax Analysis ===\n";
        std::cout << "Top-level declarations: " << program.decls.size() << "\n\n";

        // Semantic analysis
        SemanticAnalyzer analyzer;
        analyzer.analyze(program, enableOptimizations);

        std::cout << "=== Semantic Analysis ===\n";

        // Print diagnostics
        const auto& diagnostics = analyzer.diagnostics();
        if (diagnostics.empty()) {
            std::cout << "No errors or warnings.\n";
        } else {
            for (const auto& diag : diagnostics) {
                std::cout << diag.format() << "\n";
            }
        }
        std::cout << "\n";

        if (enableOptimizations) {
            const auto& stats = analyzer.stats();
            std::cout << "=== Optimization Statistics ===\n";
            std::cout << "Constants simplified:       " << stats.constantsSimplified << "\n";
            std::cout << "Unused variables removed:   " << stats.unusedVariablesRemoved << "\n";
            std::cout << "Functions inlined:          " << stats.functionsInlined << "\n";
            std::cout << "Branches simplified:        " << stats.branchesSimplified << "\n";
            std::cout << "Unreachable code removed:   " << stats.unreachableCodeRemoved << "\n";
            std::cout << "\n";
        }

        if (!analyzer.hasErrors()) {
            std::cout << "=== " << (enableOptimizations ? "Optimized " : "") << "AST ===\n";
            printProgram(program, std::cout);
        }

        return analyzer.hasErrors() ? 1 : 0;

    } catch (const LexerError& e) {
        std::cerr << e.what() << "\n";
        return 1;
    } catch (const ParserError& e) {
        std::cerr << e.what() << "\n";
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
}
