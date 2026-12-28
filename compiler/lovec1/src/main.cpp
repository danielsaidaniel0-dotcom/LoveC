#include "lexer.hpp"
#include "parser.hpp"
#include "codegen.hpp"

#include <llvm/ADT/SmallVector.h>
#include <llvm/Support/Program.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <unordered_set>

namespace {

constexpr const char* LOVEC_VERSION = "1.0.0";

void printHelp() {
    std::cout
        << "LoveC Compiler " << LOVEC_VERSION << "\n\n"
        << "Usage:\n"
        << "  lovec [options]\n"
        << "  lovec <source.lc>\n"
        << "  lovec <source.lc> <output.ll>\n"
        << "  lovec <source.lc> --emit-llvm <output.ll>\n"
        << "  lovec <source.lc> -o <executable>\n\n"
        << "Options:\n"
        << "  -h, --help       Display this help message\n"
        << "  -v, --version    Display compiler version\n"
        << "      --emit-llvm  Generate LLVM IR instead of an executable\n"
        << "  -o <file>        Generate a native executable\n";
}


bool containsImport(const lovec1::Node& node) {
    if (node.type == lovec1::NodeType::Import)
        return true;

    for (const auto& child : node.children) {
        if (containsImport(child))
            return true;
    }

    return false;
}

void appendModule(
    const std::filesystem::path& modulePath,
    const std::string& moduleSource,
    bool isRoot,
    lovec1::Node& combinedProgram,
    std::unordered_set<std::string>& activeModules,
    std::unordered_set<std::string>& loadedModules
) {
    std::error_code pathError;
    auto canonicalPath =
        std::filesystem::weakly_canonical(modulePath, pathError);

    if (pathError) {
        throw std::runtime_error(
            "Cannot resolve source path: " + modulePath.string()
        );
    }

    const std::string moduleKey = canonicalPath.generic_string();

    if (activeModules.count(moduleKey)) {
        throw std::runtime_error(
            "Circular module import detected: " + canonicalPath.string()
        );
    }

    if (loadedModules.count(moduleKey))
        return;

    activeModules.insert(moduleKey);

    try {
        lovec1::Lexer lexer(moduleSource);
        auto tokens = lexer.tokenize();

        lovec1::Parser parser(std::move(tokens));
        lovec1::Node parsedProgram = parser.parse();

        if (parsedProgram.type != lovec1::NodeType::Program) {
            throw std::runtime_error(
                "Source did not produce a valid program."
            );
        }

        for (const auto& node : parsedProgram.children) {
            if (node.type == lovec1::NodeType::Import) {
                const auto importedPath =
                    canonicalPath.parent_path() /
                    (node.name + ".lc");

                std::ifstream importedFile(importedPath);

                if (!importedFile) {
                    throw std::runtime_error(
                        "Cannot find module '" + node.name +
                        "' imported from " + canonicalPath.string() +
                        ". Expected file: " + importedPath.string()
                    );
                }

                std::stringstream importedSource;
                importedSource << importedFile.rdbuf();

                appendModule(
                    importedPath,
                    importedSource.str(),
                    false,
                    combinedProgram,
                    activeModules,
                    loadedModules
                );

                continue;
            }

            if (containsImport(node)) {
                throw std::runtime_error(
                    "'love_use' is only allowed at the top level: " +
                    canonicalPath.string()
                );
            }

            if (!isRoot &&
                node.type == lovec1::NodeType::Function &&
                node.name == "main") {
                throw std::runtime_error(
                    "Imported module cannot define 'main': " +
                    canonicalPath.string()
                );
            }

            combinedProgram.children.push_back(node);
        }

        activeModules.erase(moduleKey);
        loadedModules.insert(moduleKey);
    } catch (const std::exception& error) {
        activeModules.erase(moduleKey);

        throw std::runtime_error(
            canonicalPath.string() + ": " + error.what()
        );
    }
}

bool pathsReferToSameFile(
    const std::string& first,
    const std::string& second
) {
    std::error_code firstError;
    std::error_code secondError;

    const auto firstPath =
        std::filesystem::weakly_canonical(first, firstError);

    const auto secondPath =
        std::filesystem::weakly_canonical(second, secondError);

    if (!firstError && !secondError) {
        return firstPath == secondPath;
    }

    return std::filesystem::path(first).lexically_normal() ==
           std::filesystem::path(second).lexically_normal();
}

int compile(
    const std::string& inputPath,
    const std::string& outputPath,
    bool nativeMode
) {
    if (inputPath.empty() || outputPath.empty()) {
        std::cerr << "Input and output paths cannot be empty.\n";
        return 1;
    }

    if (pathsReferToSameFile(inputPath, outputPath)) {
        std::cerr
            << "Output file cannot overwrite the source file.\n";
        return 1;
    }

    std::ifstream input(inputPath);

    if (!input) {
        std::cerr << "Cannot open source file: "
                  << inputPath << '\n';
        return 1;
    }

    std::stringstream source;
    source << input.rdbuf();

    const std::string irPath = nativeMode
        ? outputPath + ".lovec-tmp.ll"
        : outputPath;

    if (nativeMode) {
        std::error_code error;

        if (std::filesystem::exists(irPath, error) && !error) {
            std::cerr
                << "Temporary LLVM IR file already exists: "
                << irPath << '\n';
            return 1;
        }

        if (pathsReferToSameFile(inputPath, irPath)) {
            std::cerr
                << "Temporary output cannot overwrite the source file.\n";
            return 1;
        }
    }

    try {
        lovec1::Node program;
        program.type = lovec1::NodeType::Program;

        std::unordered_set<std::string> activeModules;
        std::unordered_set<std::string> loadedModules;

        appendModule(
            inputPath,
            source.str(),
            true,
            program,
            activeModules,
            loadedModules
        );

        lovec1::CodeGenerator generator("LoveC_Module");

        if (!generator.generate(program)) {
            for (const auto& error : generator.errors()) {
                std::cerr << "LoveC error: "
                          << error << '\n';
            }
            return 1;
        }

        if (!generator.writeIR(irPath)) {
            std::cerr << "Cannot write LLVM IR file: "
                      << irPath << '\n';
            std::remove(irPath.c_str());
            return 1;
        }

        if (!nativeMode) {
            std::cout << "LLVM IR generated: "
                      << outputPath << '\n';
            return 0;
        }

        auto clangPath = llvm::sys::findProgramByName("clang");

        if (!clangPath) {
            std::remove(irPath.c_str());
            std::cerr
                << "Cannot find Clang. "
                << "Make sure clang is installed and in PATH.\n";
            return 1;
        }

        llvm::SmallVector<llvm::StringRef, 4> arguments;
        arguments.push_back(*clangPath);
        arguments.push_back(irPath);
        arguments.push_back("-o");
        arguments.push_back(outputPath);

#ifdef _WIN32
        // Windows random-number backend requires the BCrypt system library.
        arguments.push_back("-lbcrypt");
#endif

        std::string errorMessage;
        bool executionFailed = false;

        const int result = llvm::sys::ExecuteAndWait(
            *clangPath,
            arguments,
            std::nullopt,
            {},
            0,
            0,
            &errorMessage,
            &executionFailed
        );

        std::remove(irPath.c_str());

        if (executionFailed || result != 0) {
            std::cerr << "Native compilation failed.\n";

            if (!errorMessage.empty()) {
                std::cerr << errorMessage << '\n';
            }

            return 1;
        }

        std::cout << "Native executable generated: "
                  << outputPath << '\n';

        return 0;

    } catch (const std::exception& error) {
        if (nativeMode) {
            std::remove(irPath.c_str());
        }

        std::cerr << "LoveC compiler error: "
                  << error.what() << '\n';

        return 1;
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 2) {
        const std::string option = argv[1];

        if (option == "--help" || option == "-h") {
            printHelp();
            return 0;
        }

        if (option == "--version" || option == "-v") {
            std::cout << "LoveC Compiler "
                      << LOVEC_VERSION << '\n';
            return 0;
        }
    }

    if (argc < 2 || argc > 4) {
        std::cerr << "Invalid arguments. Use 'lovec --help'.\n";
        return 1;
    }

    const std::string inputPath = argv[1];

    bool nativeMode = false;
    std::string outputPath;

    if (argc == 2) {
        outputPath = inputPath + ".ll";
    } else if (argc == 3) {
        const std::string argument = argv[2];

        if (!argument.empty() && argument[0] == '-') {
            std::cerr
                << "Invalid or incomplete option: "
                << argument << '\n';
            return 1;
        }

        outputPath = argument;
    } else {
        const std::string option = argv[2];

        if (option == "-o") {
            nativeMode = true;
            outputPath = argv[3];
        } else if (option == "--emit-llvm") {
            outputPath = argv[3];
        } else {
            std::cerr
                << "Unknown option: " << option
                << "\nUse 'lovec --help' for usage.\n";
            return 1;
        }
    }

    if (outputPath.empty()) {
        std::cerr << "Output path cannot be empty.\n";
        return 1;
    }

    return compile(inputPath, outputPath, nativeMode);
}
