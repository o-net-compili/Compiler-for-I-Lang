#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "analyzer/SemanticAnalyzer.h"
#include "codegen/WasmGenerator.h"
#include "lexer/Lexer.h"
#include "parser/Parser.h"

int main(int argc, char **argv) {
    try {
        std::string input, output;
        bool optimize = true;
        for (int i = 1; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--no-optimize")
                optimize = false;
            else if (arg == "-o" && i + 1 < argc)
                output = argv[++i];
            else if (input.empty() && !arg.empty() && arg[0] != '-')
                input = arg;
            else
                throw std::runtime_error("unexpected argument '" + arg + "'");
        }
        if (input.empty()) {
            std::cerr << "Usage: imp_compile <source.imp> [-o output.wasm] [--no-optimize]\n";
            return 2;
        }
        if (output.empty()) {
            auto path = std::filesystem::path(input);
            path.replace_extension(".wasm");
            output = path.string();
        }
        if ((std::filesystem::exists(output) && std::filesystem::equivalent(input, output)) ||
            std::filesystem::absolute(input).lexically_normal() ==
                std::filesystem::absolute(output).lexically_normal())
            throw std::runtime_error("input and output must be different files");
        std::ifstream file(input, std::ios::binary);
        if (!file)
            throw std::runtime_error("cannot open input '" + input + "'");
        std::ostringstream source;
        source << file.rdbuf();
        imp::Lexer lexer(source.str());
        imp::Parser parser(lexer.tokenize());
        auto program = parser.parseProgram();
        // Validate the original tree before any optimizer can discard nodes.
        auto bytes = imp::generateWasm(program);
        imp::SemanticAnalyzer analyzer;
        analyzer.analyze(program, optimize);
        for (const auto &diagnostic : analyzer.diagnostics())
            std::cerr << diagnostic.format() << '\n';
        if (analyzer.hasErrors())
            return 1;
        if (optimize)
            bytes = imp::generateWasm(program);
        std::ofstream result(output, std::ios::binary);
        if (!result)
            throw std::runtime_error("cannot open output '" + output + "'");
        result.write(reinterpret_cast<const char *>(bytes.data()),
                     static_cast<std::streamsize>(bytes.size()));
        result.close();
        if (!result)
            throw std::runtime_error("failed to write output '" + output + "'");
        std::cout << "Generated " << output << " (" << bytes.size() << " bytes)\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
