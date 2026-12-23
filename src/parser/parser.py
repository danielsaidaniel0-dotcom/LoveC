
class Parser:
    TYPES = (
        "TYPE_INT",
        "TYPE_STRING",
        "TYPE_FLOAT",
        "TYPE_DOUBLE",
        "TYPE_BOOL",
        "TYPE_CHAR",
    )

    def __init__(self, tokens):
        self.tokens = tokens
        self.position = 0

    # Token helpers
    def current(self):
        if self.position >= len(self.tokens):
            return None
        return self.tokens[self.position]

    def advance(self):
        token = self.current()
        if token is not None:
            self.position += 1
        return token

    def check(self, token_type, value=None):
        token = self.current()
        if token is None or token.type != token_type:
            return False
        return value is None or token.value == value

    def match(self, token_type, value=None):
        if self.check(token_type, value):
            return self.advance()
        return None

    def expect(self, token_type, value=None):
        token = self.current()

        if token is None or token.type == "EOF":
            raise SyntaxError(
                f"Expected {value or token_type}, got end of file"
            )

        if token.type != token_type:
            raise SyntaxError(
                f"Expected {token_type}, got {token.type} "
                f"at line {token.line}, column {token.column}"
            )

        if value is not None and token.value != value:
            raise SyntaxError(
                f"Expected {value}, got {token.value} "
                f"at line {token.line}, column {token.column}"
            )

        return self.advance()

    # Program
    def parse(self):
        program = []

        while not self.check("EOF"):
            if self.check("IMPORT"):
                program.append(self.parse_import())
            elif self.check("FUNCTION"):
                program.append(self.parse_function())
            else:
                token = self.current()
                raise SyntaxError(
                    f"Unexpected token {token.value} "
                    f"at line {token.line}, column {token.column}"
                )

        return {"type": "Program", "body": program}

    # Imports
    def parse_import(self):
        self.expect("IMPORT")
        module = self.expect("STRING")
        self.expect("SYMBOL", ";")

        return {
            "type": "ImportDeclaration",
            "module": module.value
        }

    # Functions
    def parse_function(self):
        self.expect("FUNCTION")
        name = self.expect("IDENTIFIER")
        self.expect("SYMBOL", "(")

        parameters = []

        if not self.check("SYMBOL", ")"):
            parameters.append(self.parse_parameter())

            while self.match("SYMBOL", ","):
                parameters.append(self.parse_parameter())

        self.expect("SYMBOL", ")")
        body = self.parse_block()

        return {
            "type": "FunctionDeclaration",
            "name": name.value,
            "parameters": parameters,
            "body": body
        }

    def parse_parameter(self):
        variable_type = self.current()

        if variable_type is None or variable_type.type not in self.TYPES:
            token = self.current()
            raise SyntaxError(
                f"Expected parameter type at line "
                f"{token.line}, column {token.column}"
            )

        self.advance()
        name = self.expect("IDENTIFIER")

        return {
            "type": variable_type.value,
            "name": name.value
        }

    # Blocks
    def parse_block(self):
        self.expect("SYMBOL", "{")
        statements = []

        while not self.check("SYMBOL", "}"):
            if self.check("EOF"):
                raise SyntaxError("Expected '}', got end of file")

            statements.append(self.parse_statement())

        self.expect("SYMBOL", "}")
        return statements

    # Statements
    def parse_statement(self):
        if self.current() is None or self.check("EOF"):
            raise SyntaxError("Expected a statement")

        if self.current().type in self.TYPES:
            return self.parse_variable_declaration()

        if self.check("RETURN"):
            return self.parse_return_statement()

        if self.check("BUILTIN_PRINT"):
            return self.parse_print_statement()

        if self.check("IF"):
            return self.parse_if_statement()

        if self.check("WHILE"):
            return self.parse_while_statement()

        if self.check("FOR"):
            return self.parse_for_statement()

        if self.check("SYMBOL", "{"):
            return {
                "type": "BlockStatement",
                "body": self.parse_block()
            }

        expression = self.parse_expression()
        self.expect("SYMBOL", ";")

        return {
            "type": "ExpressionStatement",
            "expression": expression
        }

    # Variables
    def parse_variable_declaration(self, consume_semicolon=True):
        variable_type = self.advance()
        name = self.expect("IDENTIFIER")

        self.expect("SYMBOL", "=")
        value = self.parse_expression()

        if consume_semicolon:
            self.expect("SYMBOL", ";")

        return {
            "type": "VariableDeclaration",
            "data_type": variable_type.value,
            "name": name.value,
            "value": value
        }

    # Return
    def parse_return_statement(self):
        self.expect("RETURN")

        if self.check("SYMBOL", ";"):
            value = None
        else:
            value = self.parse_expression()

        self.expect("SYMBOL", ";")

        return {
            "type": "ReturnStatement",
            "value": value
        }

    # Print
    def parse_print_statement(self):
        self.expect("BUILTIN_PRINT")
        self.expect("SYMBOL", "(")

        arguments = []

        if not self.check("SYMBOL", ")"):
            arguments.append(self.parse_expression())

            while self.match("SYMBOL", ","):
                arguments.append(self.parse_expression())

        self.expect("SYMBOL", ")")
        self.expect("SYMBOL", ";")

        return {
            "type": "PrintStatement",
            "arguments": arguments
        }

    # If / Else If / Else
    def parse_if_statement(self):
        self.expect("IF")
        self.expect("SYMBOL", "(")
        condition = self.parse_expression()
        self.expect("SYMBOL", ")")

        body = self.parse_statement()
        else_body = None

        if self.match("ELSE"):
            if self.check("IF"):
                else_body = self.parse_if_statement()
            else:
                else_body = self.parse_statement()

        return {
            "type": "IfStatement",
            "condition": condition,
            "body": body,
            "else_body": else_body
        }

    # While
    def parse_while_statement(self):
        self.expect("WHILE")
        self.expect("SYMBOL", "(")
        condition = self.parse_expression()
        self.expect("SYMBOL", ")")
        body = self.parse_statement()

        return {
            "type": "WhileStatement",
            "condition": condition,
            "body": body
        }

    # For
    def parse_for_statement(self):
        self.expect("FOR")
        self.expect("SYMBOL", "(")

        initializer = None
        condition = None
        update = None

        if self.check("SYMBOL", ";"):
            self.advance()
        elif self.current().type in self.TYPES:
            initializer = self.parse_variable_declaration()
        else:
            initializer = self.parse_expression()
            self.expect("SYMBOL", ";")

        if not self.check("SYMBOL", ";"):
            condition = self.parse_expression()

        self.expect("SYMBOL", ";")

        if not self.check("SYMBOL", ")"):
            update = self.parse_expression()

        self.expect("SYMBOL", ")")
        body = self.parse_statement()

        return {
            "type": "ForStatement",
            "initializer": initializer,
            "condition": condition,
            "update": update,
            "body": body
        }

    # Expressions
    def parse_expression(self):
        return self.parse_assignment()

    # Assignment
    def parse_assignment(self):
        left = self.parse_logical_or()

        if self.match("SYMBOL", "="):
            if left["type"] != "Identifier":
                raise SyntaxError("Invalid assignment target")

            value = self.parse_assignment()

            return {
                "type": "AssignmentExpression",
                "name": left["name"],
                "value": value
            }

        return left

    # Logical OR
    def parse_logical_or(self):
        left = self.parse_logical_and()

        while self.match("OPERATOR", "||"):
            right = self.parse_logical_and()
            left = {
                "type": "LogicalExpression",
                "operator": "||",
                "left": left,
                "right": right
            }

        return left

    # Logical AND
    def parse_logical_and(self):
        left = self.parse_comparison()

        while self.match("OPERATOR", "&&"):
            right = self.parse_comparison()
            left = {
                "type": "LogicalExpression",
                "operator": "&&",
                "left": left,
                "right": right
            }

        return left

    # Comparisons
    def parse_comparison(self):
        left = self.parse_addition()

        while self.current() is not None:
            token = self.current()

            if token.type == "OPERATOR" and token.value in (
                "==", "!=", ">=", "<="
            ):
                operator = self.advance()
            elif token.type == "SYMBOL" and token.value in (">", "<"):
                operator = self.advance()
            else:
                break

            right = self.parse_addition()

            left = {
                "type": "ComparisonExpression",
                "operator": operator.value,
                "left": left,
                "right": right
            }

        return left

    # Addition / Subtraction
    def parse_addition(self):
        left = self.parse_multiplication()

        while self.current() is not None:
            token = self.current()

            if token.type == "SYMBOL" and token.value in ("+", "-"):
                operator = self.advance()
                right = self.parse_multiplication()

                left = {
                    "type": "BinaryExpression",
                    "operator": operator.value,
                    "left": left,
                    "right": right
                }
            else:
                break

        return left

    # Multiplication / Division / Modulo
    def parse_multiplication(self):
        left = self.parse_unary()

        while self.current() is not None:
            token = self.current()

            if token.type == "SYMBOL" and token.value in ("*", "/", "%"):
                operator = self.advance()
                right = self.parse_unary()

                left = {
                    "type": "BinaryExpression",
                    "operator": operator.value,
                    "left": left,
                    "right": right
                }
            else:
                break

        return left

    # Unary
    def parse_unary(self):
        if self.check("SYMBOL", "!"):
            operator = self.advance()
            return {
                "type": "UnaryExpression",
                "operator": operator.value,
                "operand": self.parse_unary()
            }

        if self.check("SYMBOL", "-") or self.check("SYMBOL", "+"):
            operator = self.advance()
            return {
                "type": "UnaryExpression",
                "operator": operator.value,
                "operand": self.parse_unary()
            }

        return self.parse_primary()

    # Primary expressions
    def parse_primary(self):
        token = self.current()

        if token is None or token.type == "EOF":
            raise SyntaxError("Expected an expression")

        if token.type == "NUMBER":
            self.advance()
            return {
                "type": "Literal",
                "value": token.value,
                "literal_type": "number"
            }

        if token.type == "STRING":
            self.advance()
            return {
                "type": "Literal",
                "value": token.value,
                "literal_type": "string"
            }

        if token.type == "BOOLEAN":
            self.advance()
            return {
                "type": "BooleanLiteral",
                "value": token.value == "true"
            }

        if token.type == "IDENTIFIER":
            name = self.advance()

            if self.check("SYMBOL", "("):
                return self.parse_function_call(name.value)

            return {
                "type": "Identifier",
                "name": name.value
            }

        if self.match("SYMBOL", "("):
            expression = self.parse_expression()
            self.expect("SYMBOL", ")")
            return expression

        raise SyntaxError(
            f"Unexpected token {token.value} "
            f"at line {token.line}, column {token.column}"
        )

    # Function calls
    def parse_function_call(self, name):
        self.expect("SYMBOL", "(")
        arguments = []

        if not self.check("SYMBOL", ")"):
            arguments.append(self.parse_expression())

            while self.match("SYMBOL", ","):
                arguments.append(self.parse_expression())

        self.expect("SYMBOL", ")")

        return {
            "type": "FunctionCall",
            "name": name,
            "arguments": arguments
        }
