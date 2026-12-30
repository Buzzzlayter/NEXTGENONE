import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock, patch

import ng


class SolarTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        out = patch.object(ng, "OUT", Path(directory.name))
        out.start()
        self.addCleanup(out.stop)
        self.editor = Mock()
        self.state = dict(pie=False, level=ng.SOLAR, dirty_maps=1, asteroids=[
            dict(gravity=True, scale=0.75, falloff=4000, nanite=["SM_Asteroid_Test"])])

    def test_existing_session_untouched(self):
        self.editor.playing.return_value = True
        with self.assertRaises(RuntimeError):
            ng.solar(self.editor, self.state)
        self.editor.call.assert_not_called()

    def test_no_start_for_wrong_level(self):
        self.editor.playing.return_value = False
        self.state["level"] = "/Game/Other"
        self.assertIn("error", ng.solar(self.editor, self.state))
        self.editor.call.assert_not_called()

    def test_failure_stops_own_session_and_writes_report(self):
        self.editor.playing.side_effect = [False, True, True, False]
        self.editor.players.side_effect = RuntimeError("sampling failed")
        result = ng.solar(self.editor, self.state)
        self.assertEqual(result["error"], "sampling failed")
        self.assertTrue(result["pie_stopped"])
        self.assertEqual([c.args[0] for c in self.editor.call.call_args_list], ["StartPIE", "StopPIE"])
        self.assertEqual(json.loads(Path(result["report"]).read_text()), result)

    def test_side_distinguishes_world_down(self):
        sample = dict(centers=[[1, 2, 3]], position=[11, 2, 3], gravity=[0, 0, -1])
        self.assertEqual(ng.alignment(sample), 0)
        sample["gravity"] = [-1, 0, 0]
        self.assertEqual(ng.alignment(sample), 1)

    def test_zero_gravity_rejected(self):
        with self.assertRaises(RuntimeError):
            ng.alignment(dict(centers=[[1, 2, 3]], position=[11, 2, 3], gravity=[0, 0, 0]))

    @patch("ng.time.sleep")
    @patch("ng.screenshot", return_value={"screenshots": ["landing.png"]})
    def test_equator_needs_two_consecutive_grounded_samples(self, capture, sleep):
        self.editor.move_to_equator.return_value = {"target": [10, 0, 0]}
        self.editor.players.side_effect = [
            [dict(centers=[[0, 0, 0]], position=[10, 0, 0], gravity=[-1, 0, 0], grounded=grounded)]
            for grounded in (True, False, True, True)]
        result = {}
        ng.check_equator(self.editor, result)
        self.assertEqual(self.editor.players.call_count, 4)
        self.assertEqual(result["equator_screenshots"], ["landing.png"])
        capture.assert_called_once_with(self.editor)
