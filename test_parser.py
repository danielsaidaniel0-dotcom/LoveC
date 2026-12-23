from pathlib import Path

from src.lexer.lexer import Lexer
from src.parser.parser import Parser


source = Path("examples/hello.lc").read_text(encoding="utf-8")

lexer = Lexer(source)
tokens = lexer.tokenize()

parser = Parser(tokens)

# Skip the import declaration for this first test.
while parser.current().type != "FUNCTION":
    parser.advance()

result = parser.parse_function()

print("LoveC Parser Test")
print("-----------------")
print(result)