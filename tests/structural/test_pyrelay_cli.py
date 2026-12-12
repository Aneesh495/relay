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

    def test_missing_source_is_runtime_error(self):
        with tempfile.TemporaryDirectory() as directory:
            missing = str(Path(directory) / "does not exist.bas")
            result = self.run_cli(missing)
        self.assertEqual(result.returncode, 1)
        self.assertIn("Execution Error", result.stderr)


if __name__ == "__main__":
    unittest.main()
