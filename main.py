
import sys

from src.lexer.lexer import Lexer
from src.parser.parser import Parser
from src.runtime.interpreter import Interpreter


def main():
    if len(sys.argv) != 2:
        print("Usage: python main.py <file.lc>")
        return 1

    filename = sys.argv[1]

    try:
        with open(filename, "r", encoding="utf-8") as file:
            source = file.read()

        tokens = Lexer(source).tokenize()
        program = Parser(tokens).parse()

        interpreter = Interpreter()
        result = interpreter.run(program)

        return result if type(result) is int else 0

    except (SyntaxError, RuntimeError, OSError) as error:
        print(f"LoveC Error: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
