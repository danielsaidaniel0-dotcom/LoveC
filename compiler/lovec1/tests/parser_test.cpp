#include <iostream>
#include <string>
#include <vector>

#include "../src/lexer.hpp"
#include "../src/parser.hpp"

using namespace lovec1;

const char* nodeTypeName(NodeType type) {
    switch (type) {
        case NodeType::Program:     return "Program";
        case NodeType::Import:      return "Import";
        case NodeType::Function:    return "Function";
        case NodeType::Variable:    return "Variable";
        case NodeType::Assignment:  return "Assignment";
        case NodeType::Output:      return "Output";
        case NodeType::Return:      return "Return";
        case NodeType::Condition:   return "Condition";
        case NodeType::WhileLoop:   return "WhileLoop";
        case NodeType::Call:        return "Call";
        case NodeType::Literal:     return "Literal";
        case NodeType::Identifier:  return "Identifier";
        case NodeType::Unary:       return "Unary";
        case NodeType::Binary:      return "Binary";
    }
    return "Unknown";
}

void printNode(const Node& node, int depth = 0) {
    const std::string indent(static_cast<std::size_t>(depth) * 2, ' ');

    std::cout << indent << nodeTypeName(node.type);

    if (!node.name.empty())
        std::cout << " name=\"" << node.name << "\"";

    if (!node.value.empty())
        std::cout << " value=\"" << node.value << "\"";

    if (!node.returnType.empty())
        std::cout << " returnType=\"" << node.returnType << "\"";

    if (!node.operation.empty())
        std::cout << " operation=\"" << node.operation << "\"";

    std::cout << '\n';

    for (const auto& parameter : node.parameters) {
        std::cout << indent << "  Parameter: "
                  << parameter.first << " : "
                  << parameter.second << '\n';
    }

    for (const Node& child : node.children)
        printNode(child, depth + 1);
}

int main() {
    const std::string source = R"(
love_use math

love_fn add(a: int, b: int) -> int
    result: int := a + b * 2
    love_return result
end

love_fn main() -> int
    age: int := 15
    name := "LoveC"

    age = age + 1

    ? age > 10
        love_say "Hello, " + name

        ? age > 15
            love_say "Nested condition"
        otherwise
            love_say "Nested alternative"
        end
    otherwise
        love_say "Welcome!"
    end

    love_while age < 20
        age = age + 1
    end

    result := add(age, 5)

    love_say result
    love_return 0
end
)";

    Lexer lexer(source);
    auto tokens = lexer.tokenize();

    Parser parser(tokens);
    Node ast = parser.parse();

    std::cout << "LoveC AST inspection passed.\n";
    std::cout << "Top-level nodes: " << ast.children.size() << "\n\n";
    std::cout << "===== ABSTRACT SYNTAX TREE =====\n";

    printNode(ast);

    return 0;
}
