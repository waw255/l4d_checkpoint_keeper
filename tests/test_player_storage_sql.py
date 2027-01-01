"""Keep SourcePawn SQL placeholders aligned with snapshot columns and values."""
from pathlib import Path
import re
import unittest


SOURCE = Path(__file__).resolve().parents[1] / "src/modules/player_storage.inc"


def split_format_arguments(source, start):
    opening = source.index("(", start)
    depth = 1
    in_string = False
    escaped = False
    argument_start = opening + 1
    arguments = []
    for index in range(opening + 1, len(source)):
        char = source[index]
        if in_string:
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif char == '"':
                in_string = False
            continue
        if char == '"':
            in_string = True
        elif char == "(":
            depth += 1
        elif char == ")":
            depth -= 1
            if depth == 0:
                arguments.append(source[argument_start:index].strip())
                return arguments
        elif char == "," and depth == 1:
            arguments.append(source[argument_start:index].strip())
            argument_start = index + 1
    raise AssertionError("unterminated Format call")


class PlayerStorageSQLTests(unittest.TestCase):
    def test_snapshot_insert_columns_placeholders_and_arguments_match(self):
        source = SOURCE.read_text(encoding="utf-8")
        calls = []
        for match in re.finditer(r"Format\s*\(\s*query\s*,", source):
            arguments = split_format_arguments(source, match.start())
            if len(arguments) < 4 or not arguments[2].startswith('"'):
                continue
            statement = arguments[2][1:arguments[2].rfind('"')]
            if "INSERT INTO player_states(" not in statement and "INSERT OR REPLACE INTO ai_states(" not in statement:
                continue
            calls.append((statement, len(arguments) - 3))

        self.assertEqual(len(calls), 2)
        for statement, supplied_arguments in calls:
            match = re.search(r"INSERT(?: OR REPLACE)? INTO \w+\(([^)]+)\) VALUES\(([^)]+)\)", statement)
            self.assertIsNotNone(match)
            columns = match.group(1).split(",")
            values = match.group(2)
            placeholders = re.findall(r"%(?:\.\d+)?[dfs]", values)
            self.assertEqual(len(columns), len(placeholders))
            self.assertEqual(len(placeholders), supplied_arguments)


if __name__ == "__main__":
    unittest.main()
