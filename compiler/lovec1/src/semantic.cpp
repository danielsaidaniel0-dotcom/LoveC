#include "semantic.hpp"

#include <sstream>
#include <utility>

namespace lovec1 {

namespace {
const std::string ErrorType = "<error>";
const std::string IntegerArrayType = "array<int>";

class LocationGuard {
public:
    LocationGuard(
        int& line,
        int& column,
        int nextLine,
        int nextColumn
    )
        : line(line),
          column(column),
          previousLine(line),
          previousColumn(column) {
        line = nextLine;
        column = nextColumn;
    }

    ~LocationGuard() {
        line = previousLine;
        column = previousColumn;
    }

private:
    int& line;
    int& column;
    int previousLine;
    int previousColumn;
};
}

bool SemanticAnalyzer::analyze(const Node& program) {
    scopes.clear();
    functions.clear();
    diagnostics.clear();
    currentReturnType.clear();
    loopDepth = 0;
    currentLine = 1;
    currentColumn = 1;

    if (program.type != NodeType::Program) {
        report("Semantic analysis expected a Program node.");
        return false;
    }

    collectFunctions(program);

    for (const Node& node : program.children) {
        if (node.type == NodeType::Function)
            analyzeFunction(node);
    }

    return diagnostics.empty();
}

const std::vector<std::string>& SemanticAnalyzer::errors() const {
    return diagnostics;
}

void SemanticAnalyzer::report(const std::string& message) {
    diagnostics.push_back(
        "line " + std::to_string(currentLine) +
        ", column " + std::to_string(currentColumn) +
        ": " + message
    );
}

bool SemanticAnalyzer::isNumeric(const std::string& type) {
    return type == "int" || type == "float";
}

bool SemanticAnalyzer::isKnownType(const std::string& type) {
    return type == "int" ||
           type == "float" ||
           type == "bool" ||
           type == "string" ||
           isArrayType(type);
}

bool SemanticAnalyzer::isArrayType(const std::string& type) {
    return type == "array<int>" ||
           type == "array<float>" ||
           type == "array<bool>" ||
           type == "array<string>";
}

std::string SemanticAnalyzer::arrayElementType(
    const std::string& type
) {
    if (!isArrayType(type))
        return "";

    return type.substr(6, type.size() - 7);
}

void SemanticAnalyzer::collectFunctions(const Node& program) {
    for (const Node& node : program.children) {
        if (node.type != NodeType::Function)
            continue;

        LocationGuard location(
            currentLine, currentColumn, node.line, node.column
        );

        if (node.name == "love_random" ||
            node.name == "love_count") {
            report("'" + node.name +
                   "' is a reserved built-in function name.");
            continue;
        }

        if (node.name == "main" && !node.parameters.empty()) {
            report(
                "'main' is the program entry point "
                "and cannot declare parameters."
            );
        }

        if (functions.count(node.name)) {
            report("Duplicate function declaration: '" +
                   node.name + "'");
            continue;
        }

        if (!isKnownType(node.returnType)) {
            report("Function '" + node.name +
                   "' has unknown return type '" +
                   node.returnType + "'");
        }

        FunctionInfo info;
        info.parameters = node.parameters;
        info.returnType = node.returnType;

        functions.emplace(node.name, std::move(info));
    }
}

void SemanticAnalyzer::analyzeFunction(const Node& function) {
    LocationGuard location(
        currentLine, currentColumn, function.line, function.column
    );
    loopDepth = 0;
    currentReturnType = function.returnType;

    scopes.clear();
    scopes.emplace_back();

    for (const auto& parameter : function.parameters) {
        const std::string& name = parameter.first;
        const std::string& type = parameter.second;

        if (!isKnownType(type)) {
            report("Parameter '" + name +
                   "' in function '" + function.name +
                   "' has unknown type '" + type + "'");
            continue;
        }

        if (!declareVariable(name, type)) {
            report("Duplicate parameter '" + name +
                   "' in function '" + function.name + "'");
        }
    }

    analyzeStatements(function.children);

    if (!statementsAlwaysReturn(function.children)) {
        report(
            "Function '" + function.name +
            "' can reach its end without love_return."
        );
    }

    scopes.clear();
    currentReturnType.clear();
}

void SemanticAnalyzer::analyzeStatements(
    const std::vector<Node>& statements
) {
    for (const Node& statement : statements)
        analyzeStatement(statement);
}

bool SemanticAnalyzer::statementsAlwaysReturn(
    const std::vector<Node>& statements
) const {
    for (const Node& statement : statements) {
        if (statementAlwaysReturns(statement))
            return true;
    }

    return false;
}

bool SemanticAnalyzer::statementAlwaysReturns(
    const Node& node
) const {
    switch (node.type) {
        case NodeType::Return:
            return true;

        case NodeType::Program:
            return statementsAlwaysReturn(node.children);

        case NodeType::Condition:
            if (node.children.size() != 3)
                return false;

            return statementAlwaysReturns(node.children[1]) &&
                   statementAlwaysReturns(node.children[2]);

        default:
            return false;
    }
}

bool SemanticAnalyzer::declareVariable(
    const std::string& name,
    const std::string& type
) {
    if (scopes.empty())
        scopes.emplace_back();

    auto& scope = scopes.back();

    if (scope.count(name))
        return false;

    scope.emplace(name, type);
    return true;
}

std::string SemanticAnalyzer::findVariable(
    const std::string& name
) const {
    for (auto scope = scopes.rbegin(); scope != scopes.rend(); ++scope) {
        auto found = scope->find(name);

        if (found != scope->end())
            return found->second;
    }

    return "";
}

void SemanticAnalyzer::analyzeStatement(const Node& node) {
    LocationGuard location(
        currentLine, currentColumn, node.line, node.column
    );

    switch (node.type) {
        case NodeType::Program:
            scopes.emplace_back();
            analyzeStatements(node.children);
            scopes.pop_back();
            break;

        case NodeType::Import:
        case NodeType::Function:
            break;

        case NodeType::Variable: {
            if (node.children.size() != 1) {
                report("Variable '" + node.name +
                       "' must have exactly one initializer.");
                break;
            }

            std::string declaredType = node.returnType;

            if (!declaredType.empty() &&
                !isKnownType(declaredType) &&
                !isArrayType(declaredType)) {
                report("Variable '" + node.name +
                       "' has unknown type '" + declaredType + "'");
                break;
            }

            std::string inferredType;

            const Node& initializer = node.children[0];

            if (initializer.type == NodeType::ArrayLiteral &&
                initializer.children.empty() &&
                isArrayType(declaredType)) {
                inferredType = declaredType;
            } else {
                inferredType = analyzeExpression(initializer);
            }

            if (inferredType == ErrorType)
                break;

            if (declaredType.empty())
                declaredType = inferredType;

            if (declaredType != inferredType) {
                report("Type mismatch in declaration of '" +
                       node.name + "': expected " +
                       declaredType + ", got " + inferredType);
                break;
            }

            if (!declareVariable(node.name, declaredType)) {
                report("Variable '" + node.name +
                       "' is already declared in this scope.");
            }
            break;
        }

        case NodeType::Assignment: {
            std::string existingType = findVariable(node.name);

            if (existingType.empty()) {
                report("Assignment to undefined variable '" +
                       node.name + "'");
                break;
            }

            if (node.children.size() != 1) {
                report("Assignment to '" + node.name +
                       "' must have exactly one expression.");
                break;
            }

            std::string valueType =
                analyzeExpression(node.children[0], existingType);

            if (valueType != ErrorType &&
                valueType != existingType) {
                report("Type mismatch assigning to '" +
                       node.name + "': expected " +
                       existingType + ", got " + valueType);
            }
            break;
        }

        case NodeType::IndexAssignment: {
            std::string arrayType = findVariable(node.name);

            if (arrayType.empty()) {
                report("Indexed assignment to undefined variable '" +
                       node.name + "'");
                break;
            }

            if (!isArrayType(arrayType)) {
                report("Variable '" + node.name +
                       "' is not an array.");
                break;
            }

            if (node.children.size() != 2) {
                report("Indexed assignment to '" + node.name +
                       "' must contain an index and a value.");
                break;
            }

            std::string indexType =
                analyzeExpression(node.children[0]);

            std::string valueType =
                analyzeExpression(node.children[1]);

            if (indexType != ErrorType && indexType != "int") {
                report("Array index must be int, got " + indexType);
            }

            std::string elementType = arrayElementType(arrayType);

            if (valueType != ErrorType &&
                !elementType.empty() &&
                valueType != elementType) {
                report("Array element assignment expects " +
                       elementType + ", got " + valueType);
            }
            break;
        }

        case NodeType::Output:
            if (node.children.size() == 1) {
                std::string type =
                    analyzeExpression(node.children[0]);

                if (type != ErrorType && !isKnownType(type)) {
                    report("love_say cannot output values of type " +
                           type);
                }
            } else {
                report("Output statement must contain one expression.");
            }
            break;

        case NodeType::Input: {
            std::string type = findVariable(node.name);

            if (type.empty()) {
                report("love_read uses undefined variable '" +
                       node.name + "'");
            } else if (type != "int" &&
                       type != "float" &&
                       type != "string") {
                report("love_read does not support type " +
                       type + " for variable '" + node.name + "'");
            }
            break;
        }

        case NodeType::Return: {
            if (node.children.size() != 1) {
                report("Return statement must contain one expression.");
                break;
            }

            std::string actualType =
                analyzeExpression(node.children[0], currentReturnType);

            if (actualType != ErrorType &&
                actualType != currentReturnType) {
                report("Return type mismatch: function expects " +
                       currentReturnType + ", got " + actualType);
            }
            break;
        }

        case NodeType::Condition: {
            if (node.children.size() < 2 ||
                node.children.size() > 3) {
                report("Malformed condition node.");
                break;
            }

            std::string conditionType =
                analyzeExpression(node.children[0]);

            if (conditionType != ErrorType &&
                conditionType != "bool") {
                report("Condition must be bool, got " +
                       conditionType);
            }

            for (std::size_t i = 1;
                 i < node.children.size(); ++i) {
                scopes.emplace_back();
                analyzeStatement(node.children[i]);
                scopes.pop_back();
            }
            break;
        }

        case NodeType::WhileLoop: {
            if (node.children.empty()) {
                report("Malformed while-loop node.");
                break;
            }

            std::string conditionType =
                analyzeExpression(node.children[0]);

            if (conditionType != ErrorType &&
                conditionType != "bool") {
                report("While-loop condition must be bool, got " +
                       conditionType);
            }

            scopes.emplace_back();
            ++loopDepth;

            for (std::size_t i = 1;
                 i < node.children.size(); ++i) {
                analyzeStatement(node.children[i]);
            }

            --loopDepth;
            scopes.pop_back();
            break;
        }

        case NodeType::ForEach: {
            if (node.children.empty()) {
                report("Malformed love_for node.");
                break;
            }

            std::string iterableType =
                analyzeExpression(node.children[0]);

            if (iterableType == ErrorType)
                break;

            if (!isArrayType(iterableType)) {
                report("love_for requires an array, got " +
                       iterableType);
                break;
            }

            std::string elementType =
                arrayElementType(iterableType);

            scopes.emplace_back();
            ++loopDepth;

            if (!declareVariable(node.name, elementType)) {
                report("Loop variable '" + node.name +
                       "' could not be declared.");
            }

            for (std::size_t i = 1;
                 i < node.children.size(); ++i) {
                analyzeStatement(node.children[i]);
            }

            --loopDepth;
            scopes.pop_back();
            break;
        }

        case NodeType::Break:
            if (loopDepth == 0)
                report("love_break can only be used inside a loop.");
            break;

        case NodeType::Continue:
            if (loopDepth == 0)
                report("love_continue can only be used inside a loop.");
            break;

        case NodeType::Call:
            analyzeExpression(node);
            break;

        default:
            report("Unexpected expression node used as a statement.");
            break;
    }
}

std::string SemanticAnalyzer::analyzeExpression(
    const Node& node,
    const std::string& expectedType
) {
    LocationGuard location(
        currentLine, currentColumn, node.line, node.column
    );

    switch (node.type) {
        case NodeType::Literal:
            if (isKnownType(node.literalType))
                return node.literalType;

            report("Literal is missing valid type information.");
            return ErrorType;

        case NodeType::Identifier: {
            std::string type = findVariable(node.name);

            if (type.empty()) {
                report("Undefined variable '" + node.name + "'");
                return ErrorType;
            }

            return type;
        }

        case NodeType::ArrayLiteral: {
            if (node.children.empty()) {
                if (isArrayType(expectedType))
                    return expectedType;

                report("Empty arrays require an explicit array type.");
                return ErrorType;
            }

            std::string elementType;

            for (const Node& element : node.children) {
                std::string currentType =
                    analyzeExpression(element);

                if (currentType == ErrorType)
                    return ErrorType;

                if (currentType != "int" &&
                    currentType != "float" &&
                    currentType != "bool" &&
                    currentType != "string") {
                    report("Array elements must use a supported "
                           "scalar type; got " + currentType);
                    return ErrorType;
                }

                if (elementType.empty()) {
                    elementType = currentType;
                } else if (currentType != elementType) {
                    report("Array elements must all have the same type; "
                           "expected " + elementType +
                           ", got " + currentType);
                    return ErrorType;
                }
            }

            return "array<" + elementType + ">";
        }

        case NodeType::Index: {
            if (node.children.size() != 2) {
                report("Malformed array index expression.");
                return ErrorType;
            }

            std::string arrayType =
                analyzeExpression(node.children[0]);

            std::string indexType =
                analyzeExpression(node.children[1]);

            if (arrayType == ErrorType || indexType == ErrorType)
                return ErrorType;

            if (!isArrayType(arrayType)) {
                report("Indexing requires an array, got " + arrayType);
                return ErrorType;
            }

            if (indexType != "int") {
                report("Array index must be int, got " + indexType);
                return ErrorType;
            }

            return arrayElementType(arrayType);
        }

        case NodeType::Call: {
            if (node.name == "love_count") {
                if (node.children.size() != 1) {
                    report(
                        "Function 'love_count' expects 1 argument(s), got " +
                        std::to_string(node.children.size())
                    );

                    for (const Node& argument : node.children)
                        analyzeExpression(argument);

                    return ErrorType;
                }

                std::string argumentType =
                    analyzeExpression(node.children[0]);

                if (argumentType == ErrorType)
                    return ErrorType;

                if (!isArrayType(argumentType)) {
                    report("Argument 1 of function 'love_count' "
                           "expects an array, got " + argumentType);
                    return ErrorType;
                }

                return "int";
            }

            if (node.name == "love_random") {
                bool valid = true;

                if (node.children.size() != 2) {
                    report(
                        "Function 'love_random' expects 2 argument(s), got " +
                        std::to_string(node.children.size())
                    );
                    valid = false;
                }

                for (std::size_t i = 0;
                     i < node.children.size(); ++i) {
                    std::string argumentType =
                        analyzeExpression(node.children[i]);

                    if (argumentType != ErrorType &&
                        argumentType != "int") {
                        report(
                            "Argument " + std::to_string(i + 1) +
                            " of function 'love_random' expects int, got " +
                            argumentType
                        );
                        valid = false;
                    }
                }

                return valid ? "int" : ErrorType;
            }

            if (node.name == "main") {
                report(
                    "'main' is the program entry point "
                    "and cannot be called as a function."
                );

                for (const Node& argument : node.children)
                    analyzeExpression(argument);

                return ErrorType;
            }

            auto found = functions.find(node.name);

            if (found == functions.end()) {
                report("Call to undefined function '" + node.name + "'");

                for (const Node& argument : node.children)
                    analyzeExpression(argument);

                return ErrorType;
            }

            const FunctionInfo& function = found->second;

            if (node.children.size() != function.parameters.size()) {
                std::ostringstream message;
                message << "Function '" << node.name
                        << "' expects " << function.parameters.size()
                        << " argument(s), got " << node.children.size();
                report(message.str());
            }

            const std::size_t count =
                node.children.size() < function.parameters.size()
                ? node.children.size()
                : function.parameters.size();

            for (std::size_t i = 0;
                 i < node.children.size(); ++i) {
                const std::string expectedArgumentType =
                    i < count
                        ? function.parameters[i].second
                        : std::string{};

                std::string argumentType =
                    analyzeExpression(
                        node.children[i],
                        expectedArgumentType
                    );

                if (i < count &&
                    argumentType != ErrorType &&
                    argumentType != function.parameters[i].second) {
                    report("Argument " + std::to_string(i + 1) +
                           " of function '" + node.name +
                           "' expects " +
                           function.parameters[i].second +
                           ", got " + argumentType);
                }
            }

            return function.returnType;
        }

        case NodeType::Unary: {
            if (node.children.size() != 1) {
                report("Malformed unary expression.");
                return ErrorType;
            }

            std::string operand =
                analyzeExpression(node.children[0]);

            if (operand == ErrorType)
                return ErrorType;

            if (node.operation == "!") {
                if (operand != "bool") {
                    report("Operator '!' requires bool, got " +
                           operand);
                    return ErrorType;
                }

                return "bool";
            }

            if (node.operation == "-") {
                if (!isNumeric(operand)) {
                    report("Unary '-' requires a numeric value, got " +
                           operand);
                    return ErrorType;
                }

                return operand;
            }

            report("Unknown unary operator '" + node.operation + "'");
            return ErrorType;
        }

        case NodeType::Binary: {
            if (node.children.size() != 2) {
                report("Malformed binary expression.");
                return ErrorType;
            }

            std::string left =
                analyzeExpression(node.children[0]);

            std::string right =
                analyzeExpression(node.children[1]);

            if (left == ErrorType || right == ErrorType)
                return ErrorType;

            const std::string& op = node.operation;

            if (op == "&&" || op == "||") {
                if (left != "bool" || right != "bool") {
                    report("Logical operator '" + op +
                           "' requires bool operands.");
                    return ErrorType;
                }

                return "bool";
            }

            if (op == "==" || op == "!=") {
                if (left != right &&
                    !(isNumeric(left) && isNumeric(right))) {
                    report("Cannot compare " + left +
                           " with " + right);
                    return ErrorType;
                }

                if (isArrayType(left)) {
                    report("Array comparison is not supported yet.");
                    return ErrorType;
                }

                return "bool";
            }

            if (op == "<" || op == "<=" ||
                op == ">" || op == ">=") {
                if (!isNumeric(left) || !isNumeric(right)) {
                    report("Comparison operator '" + op +
                           "' requires numeric operands.");
                    return ErrorType;
                }

                return "bool";
            }

            if (op == "+") {
                if (left == "string" && right == "string")
                    return "string";

                if (isNumeric(left) && isNumeric(right)) {
                    return left == "float" || right == "float"
                        ? "float" : "int";
                }

                report("Operator '+' cannot combine " +
                       left + " and " + right);
                return ErrorType;
            }

            if (op == "-" || op == "*" ||
                op == "/" || op == "%") {
                if (!isNumeric(left) || !isNumeric(right)) {
                    report("Operator '" + op +
                           "' requires numeric operands.");
                    return ErrorType;
                }

                if (op == "%" &&
                    (left != "int" || right != "int")) {
                    report("Operator '%' requires int operands.");
                    return ErrorType;
                }

                return left == "float" || right == "float"
                    ? "float" : "int";
            }

            report("Unknown binary operator '" + op + "'");
            return ErrorType;
        }

        default:
            report("Node is not a valid expression.");
            return ErrorType;
    }
}

} // namespace lovec1
