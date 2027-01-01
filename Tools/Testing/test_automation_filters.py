"""Static contract check for the building tests selected by the Runtime suite.

Run: python Tools/Testing/test_automation_filters.py
This checks filter coverage, not Unreal test execution.
"""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]


def runtime_prefixes(runner):
    match = re.search(r"^\s*Runtime\s*=\s*'([^']+)'", runner, re.MULTILINE)
    if not match:
        raise AssertionError("Runtime filter not found")
    terms = match.group(1).split("+")
    if not all(term.startswith("StartsWith:") for term in terms):
        raise AssertionError("Expected StartsWith filters in Runtime suite")
    return [term.removeprefix("StartsWith:") for term in terms]


class AutomationFilterTests(unittest.TestCase):
    def test_runtime_covers_building_automation_tests(self):
        runner = (ROOT / "Tools/Testing/Run-NGAutomation.ps1").read_text(encoding="utf-8-sig")
        test_dir = ROOT / "Plugins/NextGenOneTests/Source/NextGenOneTestsRuntime/Private/Building"
        names = {
            name
            for path in test_dir.rglob("*.cpp")
            for name in re.findall(
                r'IMPLEMENT_SIMPLE_AUTOMATION_TEST\s*\(\s*\w+\s*,\s*"(NextGenOne\.Building[^"]+)"',
                path.read_text(encoding="utf-8-sig"),
            )
        }
        self.assertTrue(names, "No building automation tests found")
        prefixes = runtime_prefixes(runner)
        missed = sorted(name for name in names if not any(name.startswith(p) for p in prefixes))
        self.assertEqual(missed, [], "Building tests omitted from Runtime filter")


if __name__ == "__main__":
    unittest.main()
