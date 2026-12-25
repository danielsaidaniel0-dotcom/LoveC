#include "../src/lexer.hpp"

#include <iostream>
#include <unordered_map>

using namespace lovec1;

int main() {
    const std::string source = R"(
love_use math

love_fn main -> int
    age := 15

    ? age > 10
        love_say "Hello, LoveC!"
    otherwise
        love_say "Welcome!"
    end

    love_return 0
end
)";

    try {
        Lexer lexer(source);
        auto tokens = lexer.tokenize();

        for (const auto& token : tokens) {
            std::cout
                << token.line << ":"
                << token.column << "  "
                << token.lexeme << "\n";
        }

        std::cout << "\nLexer test passed.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }

    return 0;
}
