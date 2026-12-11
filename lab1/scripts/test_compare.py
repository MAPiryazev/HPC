#!/usr/bin/env python3
"""Lightweight validation for benchmark parsing and failure handling."""

import tempfile
from pathlib import Path
import unittest

from compare import execute, parse_result


class CompareTests(unittest.TestCase):
    output = ("Grid size: 20 x 20\nProcesses: 2\nIterations: 100\n"
              "Converged: yes\nFinal difference: 9.5e-6\nExecution time: 0.25 seconds\n")

    def test_valid_result(self):
        result = parse_result(self.output, 20, 2, 1e-5, 1000)
        self.assertEqual(result, {"iterations": 100, "difference": 9.5e-6, "time": 0.25})

    def test_unconverged_wrong_grid_wrong_process_and_incomplete(self):
        cases = [self.output.replace("Converged: yes", "Converged: no"),
                 self.output.replace("20 x 20", "21 x 21"),
                 self.output.replace("Processes: 2", "Processes: 4"),
                 self.output.replace("Execution time: 0.25 seconds\n", "")]
        for output in cases:
            with self.subTest(output=output), self.assertRaises(ValueError):
                parse_result(output, 20, 2, 1e-5, 1000)

    def test_failed_command_is_logged(self):
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp) / "run.log"
            with self.assertRaises(RuntimeError):
                execute(["/bin/sh", "-c", "echo failed; exit 7"], log, 20, None, 1e-5, 1000)
            self.assertIn("failed", log.read_text())


if __name__ == "__main__":
    unittest.main()
