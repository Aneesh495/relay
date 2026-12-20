"""Exercise the documented reference interpreter entry point."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class TestReferenceCLI(unittest.TestCase):
    def run_cli(self, *args: str):
        return subprocess.run(
            [sys.executable, "-m", "tools.pyrelay.runner", *args],
            cwd=ROOT, text=True, capture_output=True, timeout=10,
        )

    def test_help_does_not_try_to_open_a_file(self):
        result = self.run_cli("--help")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("usage:", result.stdout)
        self.assertEqual(result.stderr, "")

    def test_single_path_with_spaces_runs(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "example file.bas"
            source.write_text("PRINT 2 + 3\n", encoding="utf-8")
            result = self.run_cli(str(source))
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.strip(), "5")

    def test_extra_path_is_rejected_before_execution(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "example.bas"
            source.write_text("PRINT 923\n", encoding="utf-8")
            result = self.run_cli(str(source), str(source))
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertEqual(result.stdout, "")
        self.assertIn("unrecognized arguments", result.stderr)

    def test_signed_integer_arithmetic_matches_native_basic(self):
        program = """PRINT -7 \\ 3
PRINT 7 \\ (-3)
PRINT -7 MOD 3
PRINT 7 MOD (-3)
PRINT 7.8 \\ 2.9
PRINT -7.8 MOD 2.9
PRINT 9 \\ 0.5
PRINT 9 MOD (-0.5)
"""
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory, "integer arithmetic.bas")
            source.write_text(program, encoding="utf-8")
            stdout = self.run_cli(str(source))
            self.assertEqual(stdout.returncode, 0, stdout.stderr)
            expected = ["-2", "-2", "-1", "1", "3", "-1", "0", "0"]
            self.assertEqual(stdout.stdout.split(), expected)
            native = ROOT / "bin" / "relay"
            if native.is_file():
                result = subprocess.run([str(native), "run", str(source)], cwd=directory,
                                        text=True, capture_output=True, timeout=10)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(result.stdout.split(), expected)

    def test_not_matches_native_integer_coercion(self):
        program = """PRINT NOT 0.5
PRINT NOT (-0.5)
PRINT NOT 2.5
PRINT NOT 0
PRINT NOT "label"
"""
        expected = ["1", "1", "0", "1", "1"]
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory, "logical not.bas")
            source.write_text(program, encoding="utf-8")
            native = ROOT / "bin" / "relay"
            if native.is_file():
                result = subprocess.run([str(native), "run", str(source)], cwd=directory,
                                        text=True, capture_output=True, timeout=10)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(result.stdout.split(), expected)

            reference = self.run_cli(str(source))
            self.assertEqual(reference.returncode, 0, reference.stderr)
            self.assertEqual(reference.stdout.split(), expected)

    def test_bitwise_operators_match_native_operand_coercion(self):
        program = """PRINT "unused" AND 7
PRINT 4 OR "unused"
PRINT "unused" XOR 6
PRINT (-2.9) AND 7.8
PRINT 4 OR 2
PRINT 7 XOR 3
"""
        expected = ["0", "4", "6", "6", "6", "4"]
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory, "bitwise operands.bas")
            source.write_text(program, encoding="utf-8")
            native = ROOT / "bin" / "relay"
            if native.is_file():
                result = subprocess.run([str(native), "run", str(source)], cwd=directory,
                                        text=True, capture_output=True, timeout=10)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(result.stdout.split(), expected)
            reference = self.run_cli(str(source))
            self.assertEqual(reference.returncode, 0, reference.stderr)
            self.assertEqual(reference.stdout.split(), expected)

    def test_leading_decimal_literals_in_both_runners(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "leading decimals.bas"
            source.write_text("PRINT .5 + .25\nPRINT -.125\nPRINT .5e1\n", encoding="utf-8")
            commands = [[sys.executable, "-m", "tools.pyrelay.runner", str(source)]]
            native = ROOT / "bin" / "relay"
            if native.is_file():
                commands.append([str(native), "run", str(source)])
            for command in commands:
                with self.subTest(command=command[0]):
                    result = subprocess.run(command, cwd=ROOT, text=True, capture_output=True, timeout=10)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertEqual([float(line) for line in result.stdout.splitlines()], [0.75, -0.125, 5.0])

    def test_unterminated_string_is_not_executed(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory, "truncated.bas")
            source.write_text('PRINT "truncated', encoding="utf-8")
            result = self.run_cli(str(source))
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stdout, "")
        self.assertIn("Unterminated string at line 1, column 7", result.stderr)

    def test_missing_source_is_runtime_error(self):
        with tempfile.TemporaryDirectory() as directory:
            missing = str(Path(directory) / "does not exist.bas")
            result = self.run_cli(missing)
        self.assertEqual(result.returncode, 1)
        self.assertIn("Execution Error", result.stderr)


if __name__ == "__main__":
    unittest.main()
