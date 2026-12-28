#include "parser.hpp"

#include <stdexcept>
#include <utility>

namespace lovec1 {

Parser::Parser(std::vector<Token> tokens)
    : tokens(std::move(tokens)) {
    if (this->tokens.empty() ||
        this->tokens.back().type != TokenType::EndOfFile) {
        throw std::runtime_error(
            "LoveC Parser Error: Missing end-of-file token"
        );
    }
}

const Token& Parser::peek() const {
    return tokens[position];
}

const Token& Parser::previous() const {
    return tokens[position - 1];
}

const Token& Parser::advance() {
    if (!isAtEnd())
        ++position;

    return previous();
}

bool Parser::isAtEnd() const {
    return peek().type == TokenType::EndOfFile;
}

bool Parser::check(TokenType type) const {
    return peek().type == type;
}

bool Parser::match(TokenType type) {
    if (!check(type))
        return false;

    advance();
    return true;
}

const Token& Parser::expect(
    TokenType type,
    const std::string& message
) {
    if (check(type))
        return advance();

    reportError(message);
    throw std::runtime_error(message);
}

void Parser::reportError(const std::string& message) const {
    throw std::runtime_error(
        "LoveC Parser Error at line " +
        std::to_string(peek().line) +
        ", column " +
        std::to_string(peek().column) +
        ": " + message
    );
}

void Parser::skipNewlines() {
    while (match(TokenType::Newline)) {}
}

void Parser::requireLineEnd() {
    if (!check(TokenType::Newline) &&
        !check(TokenType::End) &&
        !check(TokenType::Otherwise) &&
        !isAtEnd()) {
        reportError("Expected end of line");
    }

    skipNewlines();
}

std::string Parser::parseType() {
    std::string type = expect(
        TokenType::Identifier,
        "Expected a type name"
    ).lexeme;

    if (type != "array")
        return type;

    expect(TokenType::Less, "Expected '<' after array");

    std::string elementType = expect(
        TokenType::Identifier,
        "Expected an array element type"
    ).lexeme;

    expect(
        TokenType::Greater,
        "Expected '>' after array element type"
    );

    return "array<" + elementType + ">";
}

Node Parser::parse() {
    Node program;
    program.type = NodeType::Program;

    skipNewlines();

    while (!isAtEnd()) {
        program.children.push_back(parseStatement());
        skipNewlines();
    }

    return program;
}

Node Parser::parseStatement() {
    const Token start = peek();
    Node node;

    if (match(TokenType::LoveUse))
        node = parseImport();
    else if (match(TokenType::LoveFn))
        node = parseFunction();
    else if (match(TokenType::LoveSay))
        node = parseOutput();
    else if (match(TokenType::LoveRead))
        node = parseRead();
    else if (match(TokenType::LoveReturn))
        node = parseReturn();
    else if (match(TokenType::Question))
        node = parseCondition();
    else if (match(TokenType::LoveWhile))
        node = parseWhile();
    else if (match(TokenType::LoveFor))
        node = parseForEach();
    else if (match(TokenType::LoveBreak)) {
        node.type = NodeType::Break;
        requireLineEnd();
    }
    else if (match(TokenType::LoveContinue)) {
        node.type = NodeType::Continue;
        requireLineEnd();
    }
    else if (check(TokenType::Identifier) &&
             position + 1 < tokens.size()) {
        TokenType next = tokens[position + 1].type;

        if (next == TokenType::Assign ||
            next == TokenType::Colon) {
            node = parseVariable();
        }
        else if (next == TokenType::SetAssign) {
            node = parseAssignment();
        }
        else if (next == TokenType::LeftBracket) {
            std::size_t cursor = position + 1;
            int depth = 0;

            for (; cursor < tokens.size(); ++cursor) {
                if (tokens[cursor].type == TokenType::LeftBracket)
                    ++depth;
                else if (tokens[cursor].type == TokenType::RightBracket) {
                    --depth;
                    if (depth == 0) {
                        ++cursor;
                        break;
                    }
                }
            }

            if (depth == 0 &&
                cursor < tokens.size() &&
                tokens[cursor].type == TokenType::SetAssign) {
                node = parseIndexAssignment();
            }
            else {
                reportError("Unexpected token '" + peek().lexeme + "'");
            }
        }
        else if (next == TokenType::LeftParen) {
            node = parseCallStatement();
        }
        else {
            reportError("Unexpected token '" + peek().lexeme + "'");
        }
    }
    else {
        reportError("Unexpected token '" + peek().lexeme + "'");
    }

    node.line = start.line;
    node.column = start.column;
    return node;
}

Node Parser::parseImport() {
    Node node;
    node.type = NodeType::Import;

    node.name = expect(
        TokenType::Identifier,
        "Expected module name after love_use"
    ).lexeme;

    requireLineEnd();
    return node;
}

Node Parser::parseFunction() {
    Node node;
    node.type = NodeType::Function;

    node.name = expect(
        TokenType::Identifier,
        "Expected function name"
    ).lexeme;

    expect(TokenType::LeftParen, "Expected '(' after function name");

    if (!check(TokenType::RightParen)) {
        do {
            std::string parameterName = expect(
                TokenType::Identifier,
                "Expected parameter name"
            ).lexeme;

            expect(TokenType::Colon, "Expected ':' after parameter name");

            std::string parameterType = parseType();

            node.parameters.emplace_back(
                parameterName,
                parameterType
            );

        } while (match(TokenType::Comma));
    }

    expect(TokenType::RightParen, "Expected ')' after parameters");
    expect(TokenType::Arrow, "Expected '->' after function parameters");

    node.returnType = parseType();

    requireLineEnd();

    node.children = parseBlock();

    expect(TokenType::End, "Expected 'end' after function");
    requireLineEnd();

    return node;
}

Node Parser::parseVariable() {
    Node node;
    node.type = NodeType::Variable;

    node.name = expect(
        TokenType::Identifier,
        "Expected variable name"
    ).lexeme;

    if (match(TokenType::Colon))
        node.returnType = parseType();

    expect(TokenType::Assign, "Expected ':=' in variable declaration");

    node.children.push_back(parseExpression());

    requireLineEnd();
    return node;
}

Node Parser::parseAssignment() {
    Node node;
    node.type = NodeType::Assignment;

    node.name = expect(
        TokenType::Identifier,
        "Expected variable name"
    ).lexeme;

    expect(TokenType::SetAssign, "Expected '=' in assignment");

    node.children.push_back(parseExpression());

    requireLineEnd();
    return node;
}

Node Parser::parseIndexAssignment() {
    Node node;
    node.type = NodeType::IndexAssignment;

    node.name = expect(
        TokenType::Identifier,
        "Expected array name"
    ).lexeme;

    expect(TokenType::LeftBracket, "Expected '[' after array name");

    node.children.push_back(parseExpression());

    expect(TokenType::RightBracket, "Expected ']' after array index");
    expect(TokenType::SetAssign, "Expected '=' after array index");

    node.children.push_back(parseExpression());

    requireLineEnd();
    return node;
}

Node Parser::parseOutput() {
    Node node;
    node.type = NodeType::Output;

    node.children.push_back(parseExpression());

    requireLineEnd();
    return node;
}

Node Parser::parseRead() {
    Node node;
    node.type = NodeType::Input;

    node.name = expect(
        TokenType::Identifier,
        "Expected variable name after love_read"
    ).lexeme;

    requireLineEnd();
    return node;
}

Node Parser::parseReturn() {
    Node node;
    node.type = NodeType::Return;

    node.children.push_back(parseExpression());

    requireLineEnd();
    return node;
}

Node Parser::parseCondition() {
    Node node;
    node.type = NodeType::Condition;

    node.children.push_back(parseExpression());
    requireLineEnd();

    Node thenBlock;
    thenBlock.type = NodeType::Program;
    thenBlock.name = "then";
    thenBlock.children = parseBlock(true);

    node.children.push_back(std::move(thenBlock));

    if (match(TokenType::Otherwise)) {
        requireLineEnd();

        Node alternative;
        alternative.type = NodeType::Program;
        alternative.name = "otherwise";
        alternative.children = parseBlock();

        node.children.push_back(std::move(alternative));
    }

    expect(TokenType::End, "Expected 'end' after condition");
    requireLineEnd();

    return node;
}

Node Parser::parseWhile() {
    Node node;
    node.type = NodeType::WhileLoop;

    node.children.push_back(parseExpression());
    requireLineEnd();

    std::vector<Node> body = parseBlock();

    node.children.insert(
        node.children.end(),
        body.begin(),
        body.end()
    );

    expect(TokenType::End, "Expected 'end' after loop");
    requireLineEnd();

    return node;
}

Node Parser::parseForEach() {
    Node node;
    node.type = NodeType::ForEach;

    node.name = expect(
        TokenType::Identifier,
        "Expected loop variable after love_for"
    ).lexeme;

    expect(TokenType::In, "Expected 'in' after loop variable");

    // Child 0 is the iterable expression.
    node.children.push_back(parseExpression());

    requireLineEnd();

    // Remaining children are the loop body.
    std::vector<Node> body = parseBlock();

    node.children.insert(
        node.children.end(),
        body.begin(),
        body.end()
    );

    expect(TokenType::End, "Expected 'end' after love_for loop");
    requireLineEnd();

    return node;
}

std::vector<Node> Parser::parseBlock(bool allowOtherwise) {
    std::vector<Node> statements;

    skipNewlines();

    while (!isAtEnd() &&
           !check(TokenType::End) &&
           !(allowOtherwise && check(TokenType::Otherwise))) {
        statements.push_back(parseStatement());
        skipNewlines();
    }

    return statements;
}

Node Parser::parseCallStatement() {
    Node expression = parsePrimary();

    if (expression.type != NodeType::Call)
        reportError("Expected a function call");

    requireLineEnd();
    return expression;
}

int Parser::precedence(TokenType type) const {
    switch (type) {
        case TokenType::Or:           return 1;
        case TokenType::And:          return 2;
        case TokenType::Equal:
        case TokenType::NotEqual:     return 3;
        case TokenType::Less:
        case TokenType::LessEqual:
        case TokenType::Greater:
        case TokenType::GreaterEqual: return 4;
        case TokenType::Plus:
        case TokenType::Minus:        return 5;
        case TokenType::Star:
        case TokenType::Slash:
        case TokenType::Percent:      return 6;
        default:                      return 0;
    }
}

Node Parser::parseExpression() {
    return parseBinary(1);
}

Node Parser::parseBinary(int minimumPrecedence) {
    Node left = parseUnary();

    while (true) {
        int currentPrecedence = precedence(peek().type);

        if (currentPrecedence < minimumPrecedence)
            break;

        Token operation = advance();

        Node right = parseBinary(currentPrecedence + 1);

        std::string operatorText;

        switch (operation.type) {
            case TokenType::Or:           operatorText = "||"; break;
            case TokenType::And:          operatorText = "&&"; break;
            case TokenType::Equal:        operatorText = "=="; break;
            case TokenType::NotEqual:     operatorText = "!="; break;
            case TokenType::Less:         operatorText = "<"; break;
            case TokenType::LessEqual:    operatorText = "<="; break;
            case TokenType::Greater:      operatorText = ">"; break;
            case TokenType::GreaterEqual: operatorText = ">="; break;
            case TokenType::Plus:         operatorText = "+"; break;
            case TokenType::Minus:        operatorText = "-"; break;
            case TokenType::Star:         operatorText = "*"; break;
            case TokenType::Slash:        operatorText = "/"; break;
            case TokenType::Percent:      operatorText = "%"; break;
            default:
                reportError("Unsupported binary operator");
        }

        Node binary;
        binary.type = NodeType::Binary;
        binary.line = operation.line;
        binary.column = operation.column;
        binary.operation = operatorText;
        binary.children.push_back(std::move(left));
        binary.children.push_back(std::move(right));

        left = std::move(binary);
    }

    return left;
}

Node Parser::parseUnary() {
    if (check(TokenType::Minus) || check(TokenType::Not)) {
        Token operationToken = advance();
        TokenType operation = operationToken.type;

        Node node;
        node.type = NodeType::Unary;
        node.line = operationToken.line;
        node.column = operationToken.column;
        node.operation =
            operation == TokenType::Minus ? "-" : "!";

        node.children.push_back(parseUnary());
        return node;
    }

    return parsePrimary();
}

Node Parser::parsePrimary() {
    Node node;
    const Token start = peek();

    if (match(TokenType::Integer) ||
        match(TokenType::Float) ||
        match(TokenType::String) ||
        match(TokenType::True) ||
        match(TokenType::False)) {

        const Token& token = previous();

        node.type = NodeType::Literal;
        node.line = token.line;
        node.column = token.column;
        node.value = token.lexeme;

        switch (token.type) {
            case TokenType::Integer:
                node.literalType = "int";
                break;
            case TokenType::Float:
                node.literalType = "float";
                break;
            case TokenType::String:
                node.literalType = "string";
                break;
            case TokenType::True:
                node.literalType = "bool";
                node.value = "true";
                break;
            case TokenType::False:
                node.literalType = "bool";
                node.value = "false";
                break;
            default:
                break;
        }

    } else if (match(TokenType::Identifier)) {
        const Token identifier = previous();
        std::string name = identifier.lexeme;
        node.line = identifier.line;
        node.column = identifier.column;

        if (match(TokenType::LeftParen)) {
            node.type = NodeType::Call;
            node.name = name;

            if (!check(TokenType::RightParen)) {
                do {
                    node.children.push_back(parseExpression());
                } while (match(TokenType::Comma));
            }

            expect(
                TokenType::RightParen,
                "Expected ')' after arguments"
            );
        } else {
            node.type = NodeType::Identifier;
            node.name = name;
        }

    } else if (match(TokenType::LeftParen)) {
        node = parseExpression();

        expect(
            TokenType::RightParen,
            "Expected ')' after expression"
        );

    } else if (match(TokenType::LeftBracket)) {
        node.type = NodeType::ArrayLiteral;
        node.line = start.line;
        node.column = start.column;

        if (!check(TokenType::RightBracket)) {
            do {
                node.children.push_back(parseExpression());
            } while (match(TokenType::Comma));
        }

        expect(
            TokenType::RightBracket,
            "Expected ']' after array elements"
        );

    } else {
        reportError("Expected expression");
        throw std::runtime_error("Expected expression");
    }

    // Postfix indexing:
    // scores[0]
    // values[index + 1]
    while (match(TokenType::LeftBracket)) {
        const Token bracket = previous();
        Node index;
        index.type = NodeType::Index;
        index.line = bracket.line;
        index.column = bracket.column;

        index.children.push_back(std::move(node));
        index.children.push_back(parseExpression());

        expect(
            TokenType::RightBracket,
            "Expected ']' after array index"
        );

        node = std::move(index);
    }

    return node;
}

} // namespace lovec1
