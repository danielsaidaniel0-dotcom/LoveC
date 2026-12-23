import unittest

from src.runtime.environment import Environment


class TestEnvironment(unittest.TestCase):

    def setUp(self):
        self.env = Environment()

    def test_valid_integer(self):
        self.env.declare("age", 15, "int")
        self.assertEqual(self.env.get("age"), 15)

    def test_reject_string_as_integer(self):
        with self.assertRaises(RuntimeError):
            self.env.declare("age", "15", "int")

    def test_reject_boolean_as_integer(self):
        with self.assertRaises(RuntimeError):
            self.env.declare("age", True, "int")

    def test_valid_boolean(self):
        self.env.declare("active", True, "bool")
        self.assertIs(self.env.get("active"), True)

    def test_reject_integer_as_boolean(self):
        with self.assertRaises(RuntimeError):
            self.env.declare("active", 1, "bool")

    def test_valid_string(self):
        self.env.declare("name", "Mahiru", "string")
        self.assertEqual(self.env.get("name"), "Mahiru")

    def test_valid_character(self):
        self.env.declare("letter", "A", "char")
        self.assertEqual(self.env.get("letter"), "A")

    def test_reject_multiple_characters(self):
        with self.assertRaises(RuntimeError):
            self.env.declare("letter", "AB", "char")

    def test_assignment_type_check(self):
        self.env.declare("score", 100, "int")
        with self.assertRaises(RuntimeError):
            self.env.assign("score", "one hundred")

    def test_parent_scope_assignment(self):
        self.env.declare("score", 100, "int")
        child = Environment(self.env)
        child.assign("score", 200)
        self.assertEqual(self.env.get("score"), 200)

    def test_duplicate_variable(self):
        self.env.declare("score", 100, "int")
        with self.assertRaises(RuntimeError):
            self.env.declare("score", 200, "int")

    def test_unknown_type(self):
        with self.assertRaises(RuntimeError):
            self.env.declare("data", 10, "unknown")


if __name__ == "__main__":
    unittest.main()
