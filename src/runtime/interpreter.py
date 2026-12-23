
from src.runtime.environment import Environment


class ReturnSignal(Exception):
    def __init__(self, value):
        self.value = value


class Interpreter:
    def __init__(self):
        self.functions = {}
        self.environment = Environment()

    def run(self, program):
        # Register functions before execution.
        for declaration in program["body"]:
            kind = declaration["type"]

            if kind == "FunctionDeclaration":
                name = declaration["name"]

                if name in self.functions:
                    raise RuntimeError(
                        f"Function '{name}' already exists"
                    )

                self.functions[name] = declaration

            elif kind != "ImportDeclaration":
                raise RuntimeError(
                    f"Unsupported top-level declaration: {kind}"
                )

        if "main" not in self.functions:
            raise RuntimeError("Missing main() function")

        return self.call_function("main", [])

    def call_function(self, name, arguments):
        if name not in self.functions:
            raise RuntimeError(
                f"Undefined function '{name}'"
            )

        function = self.functions[name]
        parameters = function["parameters"]

        if len(arguments) != len(parameters):
            raise RuntimeError(
                f"Function '{name}' expected "
                f"{len(parameters)} arguments, "
                f"got {len(arguments)}"
            )

        environment = Environment()

        for parameter, value in zip(parameters, arguments):
            environment.declare(
                parameter["name"],
                value,
                parameter["type"]
            )

        try:
            self.execute_body(function["body"], environment)
        except ReturnSignal as result:
            return result.value

        return None

    def execute_body(self, body, environment):
        for statement in body:
            self.execute_statement(statement, environment)

    def execute_scoped_statement(self, statement, environment):
        if statement["type"] == "BlockStatement":
            self.execute_statement(statement, environment)
        else:
            self.execute_statement(
                statement,
                Environment(environment)
            )

    def execute_statement(self, statement, environment):
        kind = statement["type"]

        if kind == "VariableDeclaration":
            value = self.evaluate(
                statement["value"], environment
            )

            environment.declare(
                statement["name"],
                value,
                statement["data_type"]
            )

        elif kind == "ReturnStatement":
            value = (
                self.evaluate(statement["value"], environment)
                if statement["value"] is not None
                else None
            )

            raise ReturnSignal(value)

        elif kind == "PrintStatement":
            values = [
                self.evaluate(argument, environment)
                for argument in statement["arguments"]
            ]

            print(*values)

        elif kind == "ExpressionStatement":
            self.evaluate(
                statement["expression"], environment
            )

        elif kind == "BlockStatement":
            block_environment = Environment(environment)
            self.execute_body(
                statement["body"],
                block_environment
            )

        elif kind == "IfStatement":
            condition = self.evaluate(
                statement["condition"], environment
            )

            self.require_boolean(condition, "if condition")

            if condition:
                self.execute_scoped_statement(
                    statement["body"], environment
                )
            elif statement["else_body"] is not None:
                self.execute_scoped_statement(
                    statement["else_body"], environment
                )

        elif kind == "WhileStatement":
            while True:
                condition = self.evaluate(
                    statement["condition"], environment
                )

                self.require_boolean(condition, "while condition")

                if not condition:
                    break

                self.execute_scoped_statement(
                    statement["body"], environment
                )

        elif kind == "ForStatement":
            loop_environment = Environment(environment)

            initializer = statement["initializer"]

            if initializer is not None:
                if initializer["type"] == "VariableDeclaration":
                    self.execute_statement(
                        initializer, loop_environment
                    )
                else:
                    self.evaluate(
                        initializer, loop_environment
                    )

            while True:
                condition = statement["condition"]

                if condition is not None:
                    result = self.evaluate(
                        condition, loop_environment
                    )

                    self.require_boolean(result, "for condition")

                    if not result:
                        break

                self.execute_scoped_statement(
                    statement["body"], loop_environment
                )

                update = statement["update"]

                if update is not None:
                    self.evaluate(update, loop_environment)

        else:
            raise RuntimeError(
                f"Unsupported statement: {kind}"
            )

    @staticmethod
    def require_boolean(value, context):
        if not isinstance(value, bool):
            raise RuntimeError(
                f"{context} must evaluate to a boolean"
            )

    def evaluate(self, expression, environment):
        kind = expression["type"]

        if kind == "Literal":
            value = expression["value"]

            if expression.get("literal_type") == "number":
                return (
                    float(value)
                    if "." in value
                    else int(value)
                )

            return value

        if kind == "BooleanLiteral":
            return expression["value"]

        if kind == "Identifier":
            return environment.get(expression["name"])

        if kind == "AssignmentExpression":
            value = self.evaluate(
                expression["value"], environment
            )

            return environment.assign(
                expression["name"], value
            )

        if kind == "UnaryExpression":
            value = self.evaluate(
                expression["operand"], environment
            )

            operator = expression["operator"]

            if operator == "!":
                self.require_boolean(value, "Logical NOT")
                return not value

            if operator == "-":
                return -value

            if operator == "+":
                return +value

            raise RuntimeError(
                f"Unknown unary operator: {operator}"
            )

        if kind == "LogicalExpression":
            operator = expression["operator"]

            left = self.evaluate(
                expression["left"], environment
            )

            self.require_boolean(left, "Logical operand")

            # Short-circuit evaluation.
            if operator == "&&":
                if not left:
                    return False

                right = self.evaluate(
                    expression["right"], environment
                )

                self.require_boolean(right, "Logical operand")
                return right

            if operator == "||":
                if left:
                    return True

                right = self.evaluate(
                    expression["right"], environment
                )

                self.require_boolean(right, "Logical operand")
                return right

            raise RuntimeError(
                f"Unknown logical operator: {operator}"
            )

        if kind in ("BinaryExpression", "ComparisonExpression"):
            left = self.evaluate(
                expression["left"], environment
            )

            right = self.evaluate(
                expression["right"], environment
            )

            operator = expression["operator"]

            operations = {
                "+": lambda: left + right,
                "-": lambda: left - right,
                "*": lambda: left * right,
                "/": lambda: left / right,
                "%": lambda: left % right,
                "==": lambda: left == right,
                "!=": lambda: left != right,
                ">": lambda: left > right,
                "<": lambda: left < right,
                ">=": lambda: left >= right,
                "<=": lambda: left <= right,
            }

            if operator not in operations:
                raise RuntimeError(
                    f"Unknown operator: {operator}"
                )

            try:
                return operations[operator]()
            except ZeroDivisionError:
                raise RuntimeError(
                    "Division or modulo by zero"
                ) from None
            except TypeError as error:
                raise RuntimeError(
                    f"Invalid operands for '{operator}': {error}"
                ) from None

        if kind == "FunctionCall":
            arguments = [
                self.evaluate(argument, environment)
                for argument in expression["arguments"]
            ]

            return self.call_function(
                expression["name"], arguments
            )

        raise RuntimeError(
            f"Unknown expression: {kind}"
        )
