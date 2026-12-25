#include "lexer.hpp"

#include <cctype>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace lovec1 {

Lexer::Lexer(std::string source)
    : source(std::move(source)) {}

bool Lexer::isAtEnd() const {
    return position >= source.size();
}

char Lexer::peek() const {
    return isAtEnd() ? '\0' : source[position];
}

char Lexer::peekNext() const {
    if (position + 1 >= source.size())
        return '\0';

    return source[position + 1];
}

char Lexer::advance() {
    if (isAtEnd())
        return '\0';

    char c = source[position++];

    if (c == '\n') {
        ++line;
        column = 1;
    } else {
        ++column;
    }

    return c;
}

bool Lexer::match(char expected) {
    if (isAtEnd() || peek() != expected)
        return false;

    advance();
    return true;
}

void Lexer::addToken(TokenType type) {
    tokens.push_back({
        type,
        "",
        line,
        column
    });
}

bool Lexer::isAlpha(char c) {
    return (c >= 'a' && c <= 'z') ||
           (c >= 'A' && c <= 'Z') ||
           c == '_';
}

bool Lexer::isDigit(char c) {
    return c >= '0' && c <= '9';
}

bool Lexer::isAlphaNumeric(char c) {
    return isAlpha(c) || isDigit(c);
}

void Lexer::reportError(const std::string& message) const {
    throw std::runtime_error(
        "LoveC Lexer Error at line " +
        std::to_string(line) +
        ", column " +
        std::to_string(column) +
        ": " + message
    );
}

void Lexer::skipLineComment() {
    while (!isAtEnd() && peek() != '\n')
        advance();
}

void Lexer::scanIdentifier() {
    std::size_t start = position - 1;

    while (isAlphaNumeric(peek()))
        advance();

    std::string text = source.substr(
        start,
        position - start
    );

    static const std::unordered_map<std::string, TokenType>
        keywords = {
            {"love_fn", TokenType::LoveFn},
            {"love_use", TokenType::LoveUse},
            {"love_say", TokenType::LoveSay},
            {"love_read", TokenType::LoveRead},
            {"love_return", TokenType::LoveReturn},
            {"love_while", TokenType::LoveWhile},
            {"love_for", TokenType::LoveFor},
            {"love_break", TokenType::LoveBreak},
            {"love_continue", TokenType::LoveContinue},
            {"otherwise", TokenType::Otherwise},
            {"end", TokenType::End},
            {"in", TokenType::In},
            {"true", TokenType::True},
            {"false", TokenType::False}
        };

    auto it = keywords.find(text);

    tokens.push_back({
        it == keywords.end()
            ? TokenType::Identifier
            : it->second,
        text,
        line,
        column - static_cast<int>(text.size())
    });
}

void Lexer::scanNumber() {
    std::size_t start = position - 1;

    while (isDigit(peek()))
        advance();

    TokenType type = TokenType::Integer;

    if (peek() == '.' && isDigit(peekNext())) {
        type = TokenType::Float;
        advance();

        while (isDigit(peek()))
            advance();
    }

    std::string text = source.substr(
        start,
        position - start
    );

    tokens.push_back({
        type,
        text,
        line,
        column - static_cast<int>(text.size())
    });
}

void Lexer::scanString() {
    int startLine = line;
    int startColumn = column - 1;

    std::string value;

    while (!isAtEnd() && peek() != '"') {
        char c = advance();

        if (c == '\n')
            reportError("Unterminated string literal");

        if (c == '\\') {
            if (isAtEnd())
                reportError("Incomplete string escape");

            char escaped = advance();

            switch (escaped) {
                case 'n':  value += '\n'; break;
                case 't':  value += '\t'; break;
                case 'r':  value += '\r'; break;
                case '"':  value += '"';  break;
                case '\\': value += '\\'; break;

                default:
                    reportError("Unknown string escape");
            }
        } else {
            value += c;
        }
    }

    if (isAtEnd())
        reportError("Unterminated string literal");

    advance();

    tokens.push_back({
        TokenType::String,
        value,
        startLine,
        startColumn
    });
}

void Lexer::scanToken() {
    char c = advance();

    switch (c) {
        case ' ':
        case '\t':
        case '\r':
            break;

        case '\n':
            addToken(TokenType::Newline);
            break;

        case '#':
            skipLineComment();
            break;

        case '/':
            if (match('/'))
                skipLineComment();
            else
                addToken(TokenType::Slash);
            break;

        case ':':
            if (match('='))
                addToken(TokenType::Assign);
            else
                addToken(TokenType::Colon);
            break;

        case '-':
            if (match('>'))
                addToken(TokenType::Arrow);
            else
                addToken(TokenType::Minus);
            break;

        case '?':
            addToken(TokenType::Question);
            break;

        case '+': addToken(TokenType::Plus); break;
        case '*': addToken(TokenType::Star); break;
        case '%': addToken(TokenType::Percent); break;

        case '=':
            if (match('='))
                addToken(TokenType::Equal);
            else
                addToken(TokenType::SetAssign);
            break;

        case '!':
            if (match('='))
                addToken(TokenType::NotEqual);
            else
                addToken(TokenType::Not);
            break;

        case '<':
            addToken(
                match('=') ? TokenType::LessEqual
                           : TokenType::Less
            );
            break;

        case '>':
            addToken(
                match('=') ? TokenType::GreaterEqual
                           : TokenType::Greater
            );
            break;

        case '&':
            if (match('&'))
                addToken(TokenType::And);
            else
                reportError("Expected '&' after '&'");
            break;

        case '|':
            if (match('|'))
                addToken(TokenType::Or);
            else
                reportError("Expected '|' after '|'");
            break;

        case '(':
            addToken(TokenType::LeftParen);
            break;

        case ')':
            addToken(TokenType::RightParen);
            break;

        case '[':
            addToken(TokenType::LeftBracket);
            break;

        case ']':
            addToken(TokenType::RightBracket);
            break;

        case ',':
            addToken(TokenType::Comma);
            break;

        case '"':
            scanString();
            break;

        default:
            if (isAlpha(c))
                scanIdentifier();
            else if (isDigit(c))
                scanNumber();
            else
                reportError(
                    "Unexpected character '" +
                    std::string(1, c) + "'"
                );
            break;
    }
}

std::vector<Token> Lexer::tokenize() {
    while (!isAtEnd())
        scanToken();

    tokens.push_back({
        TokenType::EndOfFile,
        "",
        line,
        column
    });

    return tokens;
}

} // namespace lovec1
