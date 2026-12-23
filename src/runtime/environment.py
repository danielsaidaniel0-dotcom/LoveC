
class Environment:
    def __init__(self, parent=None):
        self.parent = parent
        self.values = {}
        self.types = {}

    def declare(self, name, value, data_type):
        if name in self.values:
            raise RuntimeError(
                f"Variable '{name}' is already declared"
            )

        self.values[name] = value
        self.types[name] = data_type

    def get(self, name):
        if name in self.values:
            return self.values[name]

        if self.parent:
            return self.parent.get(name)

        raise RuntimeError(f"Undefined variable '{name}'")

    def assign(self, name, value):
        if name in self.values:
            self.values[name] = value
            return value

        if self.parent:
            return self.parent.assign(name, value)

        raise RuntimeError(f"Undefined variable '{name}'")
