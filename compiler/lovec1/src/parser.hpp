#pragma once

#include "lexer.hpp"

#include <string>
#include <utility>
#include <vector>

namespace lovec1 {

enum class NodeType {
    Program,
    Import,
    Function,
    Variable,
    Assignment,
    IndexAssignment,
    Output,
    Input,
    Return,
    Condition,
    WhileLoop,
    ForEach,
    Break,
    Continue,
    Call,

    Literal,
    Identifier,
    ArrayLiteral,
    Index,
    Unary,
    Binary
};

struct Node {
    NodeType type = NodeType::Program;

    std::string name;
    std::string value;
    std::string returnType;
    std::string operation;
    std::string literalType;

    std::vector<std::pair<std::string, std::string>> parameters;
    std::vector<Node> children;
    int line = 1;
    int column = 1;
};

class Parser {
public:
    explicit Parser(std::vector<Token> tokens);

    Node parse();

private:
    std::vector<Token> tokens;
    std::size_t position = 0;

    const Token& peek() const;
    const Token& previous() const;
    const Token& advance();

    bool check(TokenType type) const;
    bool match(TokenType type);
    bool isAtEnd() const;

    const Token& expect(
        TokenType type,
        const std::string& message
    );

    void skipNewlines();
    void requireLineEnd();

    Node parseStatement();
    Node parseImport();
    Node parseFunction();
    Node parseVariable();
    Node parseAssignment();
    Node parseIndexAssignment();
    Node parseOutput();
    Node parseRead();
    Node parseReturn();
    Node parseCondition();
    Node parseWhile();
    Node parseForEach();
    Node parseCallStatement();

    std::vector<Node> parseBlock(bool allowOtherwise = false);

    Node parseExpression();
    Node parseBinary(int minimumPrecedence);
    Node parseUnary();
    Node parsePrimary();

    int precedence(TokenType type) const;
    std::string parseType();

    void reportError(const std::string& message) const;
};

} // namespace lovec1
