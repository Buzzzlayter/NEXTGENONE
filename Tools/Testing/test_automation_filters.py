"""Static contract check for tests selected by the Runtime suite.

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

    def test_runtime_covers_headless_map_zoom_but_not_capture(self):
        runner = (ROOT / "Tools/Testing/Run-NGAutomation.ps1").read_text(encoding="utf-8-sig")
        test_dir = ROOT / "Plugins/NextGenOneTests/Source/NextGenOneTestsRuntime/Private/Map"
        registrations = {
            name: flags
            for path in test_dir.rglob("*.cpp")
            for name, flags in re.findall(
                r'IMPLEMENT_SIMPLE_AUTOMATION_TEST\s*\(\s*\w+\s*,\s*"(NextGenOne\.Map\.[^"]+)"\s*,\s*([^)]*)\)',
                path.read_text(encoding="utf-8-sig"),
            )
        }
        self.assertIn("NextGenOne.Map.Zoom.PlayerAnchor", registrations)
        self.assertIn("NextGenOne.Map.Capture.WorldTeardown", registrations)

        prefixes = runtime_prefixes(runner)
        selected = {name for name in registrations if any(name.startswith(p) for p in prefixes)}
        zoom_tests = {name for name in registrations if name.startswith("NextGenOne.Map.Zoom.")}
        self.assertEqual(sorted(zoom_tests - selected), [], "Map zoom tests omitted from Runtime filter")
        non_null_rhi_tests = {name for name, flags in registrations.items() if "NonNullRHI" in flags}
        self.assertIn("NextGenOne.Map.Capture.WorldTeardown", non_null_rhi_tests)
        self.assertEqual(sorted(selected & non_null_rhi_tests), [], "RHI map tests selected by headless Runtime filter")


if __name__ == "__main__":
    unittest.main()
