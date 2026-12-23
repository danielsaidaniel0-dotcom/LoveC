
from dataclasses import dataclass


@dataclass
class Token:
    type: str
    value: str
    line: int
    column: int


KEYWORDS = {
    "loveimport": "IMPORT",
    "loveprint": "BUILTIN_PRINT",
    "lovefn": "FUNCTION",
    "lovereturn": "RETURN",

    "int": "TYPE_INT",
    "string": "TYPE_STRING",
    "float": "TYPE_FLOAT",
    "double": "TYPE_DOUBLE",
    "bool": "TYPE_BOOL",
    "char": "TYPE_CHAR",

    "true": "BOOLEAN",
    "false": "BOOLEAN",

    "if": "IF",
    "else": "ELSE",
    "while": "WHILE",
    "for": "FOR",
}


class Lexer:
    OPERATORS = ("==", "!=", ">=", "<=", "&&", "||")

    SYMBOLS = "{}();,=+-*/%><!"

    def __init__(self, source):
        self.source = source
        self.position = 0
        self.line = 1
        self.column = 1

    def tokenize(self):
        tokens = []

        while self.position < len(self.source):
            char = self.source[self.position]

            if char.isspace():
                self.advance()
                continue

            start_line = self.line
            start_column = self.column

            if char.isalpha() or char == "_":
                value = self.read_identifier()
                token_type = KEYWORDS.get(value, "IDENTIFIER")
                tokens.append(Token(token_type, value, start_line, start_column))

            elif char.isdigit():
                value = self.read_number()
                tokens.append(Token("NUMBER", value, start_line, start_column))

            elif char == '"':
                value = self.read_string()
                tokens.append(Token("STRING", value, start_line, start_column))

            else:
                operator = next(
                    (
                        op for op in self.OPERATORS
                        if self.source.startswith(op, self.position)
                    ),
                    None
                )

                if operator is not None:
                    tokens.append(
                        Token("OPERATOR", operator, start_line, start_column)
                    )
                    self.advance()
                    self.advance()

                elif char in self.SYMBOLS:
                    tokens.append(
                        Token("SYMBOL", char, start_line, start_column)
                    )
                    self.advance()

                else:
                    raise SyntaxError(
                        f"Unexpected character {char!r} "
                        f"at line {self.line}, column {self.column}"
                    )

        tokens.append(Token("EOF", "", self.line, self.column))
        return tokens

    def advance(self):
        if self.source[self.position] == "\n":
            self.line += 1
            self.column = 1
        else:
            self.column += 1

        self.position += 1

    def read_identifier(self):
        start = self.position

        while self.position < len(self.source):
            char = self.source[self.position]

            if not (char.isalnum() or char == "_"):
                break

            self.advance()

        return self.source[start:self.position]

    def read_number(self):
        start = self.position
        has_decimal = False

        while self.position < len(self.source):
            char = self.source[self.position]

            if char.isdigit():
                self.advance()

            elif char == "." and not has_decimal:
                has_decimal = True
                self.advance()

                if (
                    self.position >= len(self.source)
                    or not self.source[self.position].isdigit()
                ):
                    raise SyntaxError(
                        f"Invalid number at line {self.line}, "
                        f"column {self.column}"
                    )
            else:
                break

        return self.source[start:self.position]

    def read_string(self):
        self.advance()
        start = self.position

        while self.position < len(self.source):
            char = self.source[self.position]

            if char == '"':
                value = self.source[start:self.position]
                self.advance()
                return value

            if char == "\n":
                raise SyntaxError(
                    f"Unterminated string at line {self.line}, "
                    f"column {self.column}"
                )

            self.advance()

        raise SyntaxError(
            f"Unterminated string at line {self.line}, "
            f"column {self.column}"
        )
