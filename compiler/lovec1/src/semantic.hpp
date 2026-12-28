#pragma once

#include "parser.hpp"

#include <string>
#include <unordered_map>
#include <vector>

namespace lovec1 {

class SemanticAnalyzer {
public:
    bool analyze(const Node& program);
    const std::vector<std::string>& errors() const;

private:
    struct FunctionInfo {
        std::vector<std::pair<std::string, std::string>> parameters;
        std::string returnType;
    };

    using Scope = std::unordered_map<std::string, std::string>;

    std::vector<Scope> scopes;
    std::unordered_map<std::string, FunctionInfo> functions;
    std::vector<std::string> diagnostics;
    std::string currentReturnType;
    int loopDepth = 0;
    int currentLine = 1;
    int currentColumn = 1;

    void report(const std::string& message);
    void collectFunctions(const Node& program);
    void analyzeFunction(const Node& function);
    void analyzeStatements(const std::vector<Node>& statements);

    bool statementsAlwaysReturn(
        const std::vector<Node>& statements
    ) const;

    bool statementAlwaysReturns(const Node& node) const;

    void analyzeStatement(const Node& node);
    std::string analyzeExpression(
        const Node& node,
        const std::string& expectedType = {}
    );

    bool declareVariable(
        const std::string& name,
        const std::string& type
    );

    std::string findVariable(const std::string& name) const;

    static bool isNumeric(const std::string& type);
    static bool isKnownType(const std::string& type);
    static bool isArrayType(const std::string& type);
    static std::string arrayElementType(const std::string& type);
};

} // namespace lovec1
