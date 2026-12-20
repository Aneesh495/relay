"""Ensure the combined harness detects absent required fixtures."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


RUNNER = Path(__file__).resolve().parents[2] / "tools/run_all_tests.py"


class TestSuiteInventory(unittest.TestCase):
    def run_harness(self, missing):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "tools").mkdir()
            shutil.copy2(RUNNER, root / "tools/run_all_tests.py")
            # Stand in for successful execution, keeping real file discovery and
            # exit status handling in the harness under test.
            (root / "tools/pyrelay").mkdir()
            (root / "tools/pyrelay/runner.py").write_text("pass\n")
            relay = root / "bin/relay"
            relay.parent.mkdir()
            relay.write_text("#!/bin/sh\nexit 0\n")
            relay.chmod(0o755)
            for group in ("basic", "integration", "structural"):
                parent = root / "tests" / group
                parent.mkdir(parents=True)
                if group != missing:
                    name = "test_zero_em_dashes.py" if group == "structural" else "example.bas"
                    (parent / name).write_text("pass\n")
            return subprocess.run(
                [sys.executable, root / "tools/run_all_tests.py"],
                cwd=root,
                capture_output=True,
                text=True,
                timeout=10,
            )

    def test_incomplete_inventory_fails(self):
        for group, location in (
            ("basic", "tests/basic/*.bas"),
            ("integration", "tests/integration/*.bas"),
            ("structural", "tests/structural/test_zero_em_dashes.py"),
        ):
            with self.subTest(group=group):
                result = self.run_harness(group)
                self.assertNotEqual(result.returncode, 0, result.stdout)
                self.assertIn(location, result.stdout + result.stderr)
                self.assertNotIn("100% SUCCESS", result.stdout)

    def test_complete_basic_inventory_can_run_without_optional_native_unit_binaries(self):
        result = self.run_harness(None)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("5 OF 5 TEST SUITES PASSED", result.stdout)


if __name__ == "__main__":
    unittest.main()
