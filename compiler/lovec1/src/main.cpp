#include "lexer.hpp"
#include "parser.hpp"
#include "codegen.hpp"

#include <fstream>
#include <iostream>
#include <sstream>

int main(int argc, char** argv) {
    if (argc < 2 || argc > 3) {
        std::cerr << "Usage: lovec1 <source.lc> [output.ll]\n";
        return 1;
    }

    const std::string inputPath = argv[1];
    const std::string outputPath =
        argc == 3 ? argv[2] : inputPath + ".ll";

    std::ifstream input(inputPath);
    if (!input) {
        std::cerr << "Cannot open source file: " << inputPath << '\n';
        return 1;
    }

    std::stringstream source;
    source << input.rdbuf();

    try {
        lovec1::Lexer lexer(source.str());
        auto tokens = lexer.tokenize();

        lovec1::Parser parser(std::move(tokens));
        lovec1::Node program = parser.parse();

        lovec1::CodeGenerator generator("LoveC_Module");

        if (!generator.generate(program)) {
            for (const auto& error : generator.errors())
                std::cerr << "LoveC error: " << error << '\n';
            return 1;
        }

        if (!generator.writeIR(outputPath)) {
            std::cerr << "Cannot write LLVM IR file: "
                      << outputPath << '\n';
            return 1;
        }

        std::cout << "LLVM IR generated: " << outputPath << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "LoveC compiler error: "
                  << error.what() << '\n';
        return 1;
    }
}
