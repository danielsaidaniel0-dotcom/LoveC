from pathlib import Path
from src.lexer.lexer import Lexer

source_path = Path("examples/hello.lc")
source = source_path.read_text(encoding="utf-8")

lexer = Lexer(source)
tokens = lexer.tokenize()

for token in tokens:
    print(
        f"{token.type:<12} "
        f"{token.value!r:<20} "
        f"Line {token.line}, Column {token.column}"
    )