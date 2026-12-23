class Environment:
    TYPE_RULES = {
        "int": lambda value: type(value) is int,
        "float": lambda value: type(value) in (int, float),
        "double": lambda value: type(value) in (int, float),
        "string": lambda value: isinstance(value, str),
        "char": lambda value: isinstance(value, str) and len(value) == 1,
        "bool": lambda value: type(value) is bool,
    }

    def __init__(self, parent=None):
        self.parent = parent
        self.values = {}
        self.types = {}

    @staticmethod
    def normalize_type(data_type):
        if data_type.startswith("TYPE_"):
            return data_type[5:].lower()
        return data_type.lower()

    @classmethod
    def validate_type(cls, name, value, data_type):
        normalized = cls.normalize_type(data_type)
        rule = cls.TYPE_RULES.get(normalized)

        if rule is None:
            raise RuntimeError(
                f"Unknown data type '{data_type}'"
            )

        if not rule(value):
            raise RuntimeError(
                f"Type mismatch for '{name}': "
                f"expected {normalized}, "
                f"got {cls.value_type(value)}"
            )

    @staticmethod
    def value_type(value):
        if type(value) is bool:
            return "bool"
        if type(value) is int:
            return "int"
        if type(value) is float:
            return "float"
        if isinstance(value, str):
            return "string"
        if value is None:
            return "void"
        return type(value).__name__

    def declare(self, name, value, data_type):
        if name in self.values:
            raise RuntimeError(
                f"Variable '{name}' is already declared"
            )

        self.validate_type(name, value, data_type)

        self.values[name] = value
        self.types[name] = data_type

    def get(self, name):
        if name in self.values:
            return self.values[name]

        if self.parent:
            return self.parent.get(name)

        raise RuntimeError(
            f"Undefined variable '{name}'"
        )

    def get_type(self, name):
        if name in self.types:
            return self.types[name]

        if self.parent:
            return self.parent.get_type(name)

        raise RuntimeError(
            f"Undefined variable '{name}'"
        )

    def assign(self, name, value):
        if name in self.values:
            self.validate_type(
                name,
                value,
                self.types[name]
            )

            self.values[name] = value
            return value

        if self.parent:
            return self.parent.assign(name, value)

        raise RuntimeError(
            f"Undefined variable '{name}'"
        )