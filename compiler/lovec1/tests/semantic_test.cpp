#include <iostream>
#include <string>
#include <vector>
#include <exception>

#include "../src/lexer.hpp"
#include "../src/parser.hpp"
#include "../src/semantic.hpp"

using namespace lovec1;

struct TestCase {
    std::string name;
    std::string source;
    bool shouldPass;
    std::vector<std::string> expectedErrors;
};

Node parseSource(const std::string& source) {
    Lexer lexer(source);
    Parser parser(lexer.tokenize());
    return parser.parse();
}

bool runTest(const TestCase& test) {
    try {
        Node program = parseSource(test.source);
        SemanticAnalyzer analyzer;

        bool accepted = analyzer.analyze(program);

        if (accepted != test.shouldPass) {
            std::cerr << "[FAIL] " << test.name
                      << ": unexpected acceptance result.\n";

            for (const auto& error : analyzer.errors())
                std::cerr << "  " << error << '\n';

            return false;
        }

        for (const std::string& expected : test.expectedErrors) {
            bool found = false;

            for (const std::string& actual : analyzer.errors()) {
                if (actual.find(expected) != std::string::npos) {
                    found = true;
                    break;
                }
            }

            if (!found) {
                std::cerr << "[FAIL] " << test.name
                          << ": expected diagnostic not found:\n"
                          << "  " << expected << '\n';

                for (const auto& error : analyzer.errors())
                    std::cerr << "  Actual: " << error << '\n';

                return false;
            }
        }

        std::cout << "[PASS] " << test.name << '\n';
        return true;
    }
    catch (const std::exception& error) {
        std::cerr << "[FAIL] " << test.name
                  << ": unexpected exception: "
                  << error.what() << '\n';
        return false;
    }
}

int main() {
    const std::vector<TestCase> tests = {
        {
            "Valid declarations and expressions",
            R"(
love_fn main() -> int
    age: int := 15
    name := "LoveC"
    active := true
    age = age + 1
    love_say "Hello, " + name
    love_return 0
end
)",
            true,
            {}
        },

        {
            "Semantic diagnostic includes source location",
            "love_fn main() -> int\n"
            "    love_say missing\n"
            "    love_return 0\n"
            "end\n",
            false,
            {"line 2, column 14:", "Undefined variable 'missing'"}
        },

        {
            "Duplicate variable declaration",
            R"(
love_fn main() -> int
    age := 15
    age := 20
    love_return 0
end
)",
            false,
            {"already declared in this scope"}
        },

        {
            "Assignment type mismatch",
            R"(
love_fn main() -> int
    age: int := 15
    age = "Hello"
    love_return 0
end
)",
            false,
            {"Type mismatch assigning to 'age'"}
        },

        {
            "Assignment to undefined variable",
            R"(
love_fn main() -> int
    age = 15
    love_return 0
end
)",
            false,
            {"Assignment to undefined variable 'age'"}
        },

        {
            "Incorrect function argument type",
            R"(
love_fn add(a: int, b: int) -> int
    love_return a + b
end

love_fn main() -> int
    result := add("wrong", 5)
    love_return 0
end
)",
            false,
            {"Argument 1 of function 'add' expects int, got string"}
        },

        {
            "Incorrect function argument count",
            R"(
love_fn add(a: int, b: int) -> int
    love_return a + b
end

love_fn main() -> int
    result := add(5)
    love_return 0
end
)",
            false,
            {"expects 2 argument(s), got 1"}
        },

        {
            "Incorrect return type",
            R"(
love_fn main() -> int
    love_return "wrong"
end
)",
            false,
            {"Return type mismatch: function expects int, got string"}
        },

        {
            "Variable scope isolation",
            R"(
love_fn main() -> int
    ? true
        hidden := 100
    end

    love_say hidden
    love_return 0
end
)",
            false,
            {"Undefined variable 'hidden'"}
        },

        {
            "Valid nested scope",
            R"(
love_fn main() -> int
    value := 10

    ? true
        value := 20
        love_say value
    end

    love_say value
    love_return 0
end
)",
            true,
            {}
        },

        {
            "Invalid arithmetic operands",
            R"(
love_fn main() -> int
    result := "Hello" - 5
    love_return 0
end
)",
            false,
            {"Operator '-' requires numeric operands"}
        },

        {
            "Invalid logical operands",
            R"(
love_fn main() -> int
    result := 10 && true
    love_return 0
end
)",
            false,
            {"Logical operator '&&' requires bool operands"}
        },

        {
            "Non-Boolean condition",
            R"(
love_fn main() -> int
    ? 15
        love_say "Invalid"
    end
    love_return 0
end
)",
            false,
            {"Condition must be bool, got int"}
        },

        {
            "Non-Boolean while condition",
            R"(
love_fn main() -> int
    love_while 10
        love_say "Invalid"
    end
    love_return 0
end
)",
            false,
            {"While-loop condition must be bool, got int"}
        },

        {
            "Undefined function",
            R"(
love_fn main() -> int
    result := unknown(5)
    love_return 0
end
)",
            false,
            {"Call to undefined function 'unknown'"}
        },

        {
            "Duplicate function declaration",
            R"(
love_fn calculate() -> int
    love_return 1
end

love_fn calculate() -> int
    love_return 2
end
)",
            false,
            {"Duplicate function declaration: 'calculate'"}
        },

        {
            "Duplicate function parameters",
            R"(
love_fn calculate(value: int, value: int) -> int
    love_return value
end
)",
            false,
            {"Duplicate parameter 'value'"}
        },

        {
            "Both conditional branches return",
            R"(
love_fn choose(value: bool) -> int
    ? value
        love_return 1
    otherwise
        love_return 0
    end
end
)",
            true,
            {}
        },

        {
            "Only one conditional branch returns",
            R"(
love_fn choose(value: bool) -> int
    ? value
        love_return 1
    otherwise
        love_say "No return"
    end
end
)",
            false,
            {"can reach its end without love_return"}
        },

        {
            "Conditional without otherwise",
            R"(
love_fn choose(value: bool) -> int
    ? value
        love_return 1
    end
end
)",
            false,
            {"can reach its end without love_return"}
        },

        {
            "Nested conditions with all branches returning",
            R"(
love_fn choose(first: bool, second: bool) -> int
    ? first
        ? second
            love_return 1
        otherwise
            love_return 2
        end
    otherwise
        love_return 3
    end
end
)",
            true,
            {}
        },

        {
            "Return only inside a loop is not guaranteed",
            R"(
love_fn choose() -> int
    love_while false
        love_return 1
    end
end
)",
            false,
            {"can reach its end without love_return"}
        },

        {
            "Valid numeric promotion",
            R"(
love_fn main() -> int
    value := 10 + 2.5
    love_return 0
end
)",
            true,
            {}
        }
    };

    int passed = 0;
    int failed = 0;

    std::cout << "\n===== LoveC Semantic Regression Tests =====\n\n";

    for (const TestCase& test : tests) {
        if (runTest(test))
            ++passed;
        else
            ++failed;
    }

    std::cout << "\n===== Test Summary =====\n";
    std::cout << "Total:  " << tests.size() << '\n';
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';

    if (failed != 0) {
        std::cout << "\nSemantic regression tests failed.\n";
        return 1;
    }

    std::cout << "\nAll semantic regression tests passed.\n";
    return 0;
}
