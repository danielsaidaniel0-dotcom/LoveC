#pragma once

#include <string>
#include <vector>

namespace lovec1 {

enum class TokenType {
    // Keywords
    LoveFn,
    LoveUse,
    LoveSay,
    LoveRead,
    LoveReturn,
    LoveWhile,
    LoveFor,
    LoveBreak,
    LoveContinue,
    Otherwise,
    End,
    In,
    True,
    False,

    // Values
    Identifier,
    Integer,
    Float,
    String,

    // Operators
    Assign,       // :=
    SetAssign,    // =
    Arrow,        // ->
    Question,     // ?
    Plus,
    Minus,
    Star,
    Slash,
    Percent,

    Equal,        // ==
    NotEqual,     // !=
    Less,
    LessEqual,
    Greater,
    GreaterEqual,

    And,          // &&
    Or,           // ||
    Not,          // !

    // Punctuation
    LeftParen,
    RightParen,
    LeftBracket,  // [
    RightBracket, // ]
    Comma,
    Colon,

    // Structure
    Newline,
    EndOfFile
};

struct Token {
    TokenType type;
    std::string lexeme;
    int line;
    int column;
};

class Lexer {
public:
    explicit Lexer(std::string source);

    std::vector<Token> tokenize();

private:
    std::string source;
    std::vector<Token> tokens;

    std::size_t position = 0;
    int line = 1;
    int column = 1;

    bool isAtEnd() const;
    char peek() const;
    char peekNext() const;
    char advance();

    bool match(char expected);
    void addToken(TokenType type);
    void scanToken();

    void scanIdentifier();
    void scanNumber();
    void scanString();

    void skipLineComment();
    void reportError(const std::string& message) const;

    static bool isAlpha(char c);
    static bool isDigit(char c);
    static bool isAlphaNumeric(char c);
};

} // namespace lovec1
