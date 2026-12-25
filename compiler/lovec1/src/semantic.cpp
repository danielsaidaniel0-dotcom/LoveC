#include "semantic.hpp"

#include <sstream>

namespace lovec1 {

namespace {
const std::string ErrorType = "<error>";
}

bool SemanticAnalyzer::analyze(const Node& program) {
    scopes.clear();
    functions.clear();
    diagnostics.clear();
    currentReturnType.clear();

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
    diagnostics.push_back(message);
}

bool SemanticAnalyzer::isNumeric(const std::string& type) {
    return type == "int" || type == "float";
}

bool SemanticAnalyzer::isKnownType(const std::string& type) {
    return type == "int" ||
           type == "float" ||
           type == "bool" ||
           type == "string";
}

void SemanticAnalyzer::collectFunctions(const Node& program) {
    for (const Node& node : program.children) {
        if (node.type != NodeType::Function)
            continue;

        if (node.name == "love_random") {
            report("'love_random' is a reserved built-in function name.");
            continue;
        }

        if (functions.count(node.name)) {
            report("Duplicate function declaration: '" + node.name + "'");
            continue;
        }

        if (!isKnownType(node.returnType)) {
            report("Function '" + node.name +
                   "' has unknown return type '" + node.returnType + "'");
        }

        FunctionInfo info;
        info.parameters = node.parameters;
        info.returnType = node.returnType;

        functions.emplace(node.name, std::move(info));
    }
}

void SemanticAnalyzer::analyzeFunction(const Node& function) {
    loopDepth = 0;
    currentReturnType = function.returnType;
    scopes.clear();
    scopes.emplace_back();

    for (const auto& parameter : function.parameters) {
        const std::string& name = parameter.first;
        const std::string& type = parameter.second;

        if (!isKnownType(type)) {
            report("Parameter '" + name + "' in function '" +
                   function.name + "' has unknown type '" + type + "'");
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
    switch (node.type) {
        case NodeType::Program:
            scopes.emplace_back();
            analyzeStatements(node.children);
            scopes.pop_back();
            break;

        case NodeType::Import:
            // Import resolution will be implemented with the module system.
            break;

        case NodeType::Function:
            // Functions are analyzed separately after registration.
            break;

        case NodeType::Variable: {
            if (node.children.size() != 1) {
                report("Variable '" + node.name +
                       "' must have exactly one initializer.");
                break;
            }

            std::string inferredType = analyzeExpression(node.children[0]);

            if (inferredType == ErrorType)
                break;

            std::string declaredType = node.returnType.empty()
                ? inferredType
                : node.returnType;

            if (!isKnownType(declaredType)) {
                report("Variable '" + node.name +
                       "' has unknown type '" + declaredType + "'");
                break;
            }

            if (declaredType != inferredType) {
                report("Type mismatch in declaration of '" + node.name +
                       "': expected " + declaredType +
                       ", got " + inferredType);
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

            std::string valueType = analyzeExpression(node.children[0]);

            if (valueType != ErrorType && valueType != existingType) {
                report("Type mismatch assigning to '" + node.name +
                       "': expected " + existingType +
                       ", got " + valueType);
            }
            break;
        }

        case NodeType::Output:
            if (node.children.size() == 1)
                analyzeExpression(node.children[0]);
            else
                report("Output statement must contain one expression.");
            break;

        case NodeType::Input: {
            std::string type = findVariable(node.name);

            if (type.empty()) {
                report("love_read uses undefined variable '" +
                       node.name + "'");
            } else if (type != "int" &&
                       type != "float" &&
                       type != "string") {
                report("love_read does not support type " + type +
                       " for variable '" + node.name + "'");
            }
            break;
        }

        case NodeType::Return: {
            if (node.children.size() != 1) {
                report("Return statement must contain one expression.");
                break;
            }

            std::string actualType = analyzeExpression(node.children[0]);

            if (actualType != ErrorType &&
                actualType != currentReturnType) {
                report("Return type mismatch: function expects " +
                       currentReturnType + ", got " + actualType);
            }
            break;
        }

        case NodeType::Condition: {
            if (node.children.size() < 2 || node.children.size() > 3) {
                report("Malformed condition node.");
                break;
            }

            std::string conditionType =
                analyzeExpression(node.children[0]);

            if (conditionType != ErrorType && conditionType != "bool")
                report("Condition must be bool, got " + conditionType);

            for (std::size_t i = 1; i < node.children.size(); ++i) {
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

            if (conditionType != ErrorType && conditionType != "bool")
                report("While-loop condition must be bool, got " +
                       conditionType);

            scopes.emplace_back();
            ++loopDepth;

            for (std::size_t i = 1; i < node.children.size(); ++i)
                analyzeStatement(node.children[i]);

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

std::string SemanticAnalyzer::analyzeExpression(const Node& node) {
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

        case NodeType::Call: {
            if (node.name == "love_random") {
                bool valid = true;

                if (node.children.size() != 2) {
                    report(
                        "Function 'love_random' expects 2 argument(s), got " +
                        std::to_string(node.children.size())
                    );
                    valid = false;
                }

                for (std::size_t i = 0; i < node.children.size(); ++i) {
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

            for (std::size_t i = 0; i < node.children.size(); ++i) {
                std::string argumentType =
                    analyzeExpression(node.children[i]);

                if (i < count &&
                    argumentType != ErrorType &&
                    argumentType != function.parameters[i].second) {
                    report("Argument " + std::to_string(i + 1) +
                           " of function '" + node.name +
                           "' expects " + function.parameters[i].second +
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
                    report("Operator '!' requires bool, got " + operand);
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
                    report("Cannot compare " + left + " with " + right);
                    return ErrorType;
                }
                return "bool";
            }

            if (op == "<" || op == "<=" || op == ">" || op == ">=") {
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

                if (isNumeric(left) && isNumeric(right))
                    return left == "float" || right == "float"
                        ? "float" : "int";

                report("Operator '+' cannot combine " + left +
                       " and " + right);
                return ErrorType;
            }

            if (op == "-" || op == "*" || op == "/" || op == "%") {
                if (!isNumeric(left) || !isNumeric(right)) {
                    report("Operator '" + op +
                           "' requires numeric operands.");
                    return ErrorType;
                }

                if (op == "%" && (left != "int" || right != "int")) {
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
