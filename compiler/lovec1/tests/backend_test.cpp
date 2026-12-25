#include <iostream>
#include <string>

#include "../src/lexer.hpp"
#include "../src/parser.hpp"
#include "../src/codegen.hpp"

using namespace lovec1;

int main() {
    const std::string source = R"(
love_fn check() -> bool
    love_say "RIGHT SIDE EXECUTED"
    love_return true
end

love_fn main() -> int
    first := false && check()
    second := true || check()
    third := true && check()
    fourth := false || check()

    message := "Love" + "C"
    love_say message

    love_return 0
end
)";

    Lexer lexer(source);
    Parser parser(lexer.tokenize());
    Node program = parser.parse();

    CodeGenerator generator("LoveC_Backend_Test");

    if (!generator.generate(program)) {
        std::cerr << "[FAIL] LLVM code generation\n";

        for (const auto& error : generator.errors())
            std::cerr << "  " << error << '\n';

        return 1;
    }

    const std::string ir = generator.ir();

    const std::string required[] = {
        "logic.right",
        "logic.merge",
        "logic.result",
        "malloc",
        "free",
        "lovec_cleanup",
        "strlen",
        "memcpy"
    };

    for (const auto& item : required) {
        if (ir.find(item) == std::string::npos) {
            std::cerr << "[FAIL] Missing LLVM IR feature: "
                      << item << '\n';
            return 1;
        }

        std::cout << "[PASS] LLVM IR contains " << item << '\n';
    }

    std::cout << "[PASS] Backend code generation and IR verification\n";
    return 0;
}
