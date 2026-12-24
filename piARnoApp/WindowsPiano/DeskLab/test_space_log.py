"""Offline regression for press identity, cancellations and timing."""
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from analyze_glove_log import analyze, guided_report, space_report, vision_report


def summarize(text):
    return space_report([line.split() for line in text.strip().splitlines()])


class TestTrigger(unittest.TestCase):
    def test_silent_probe(self):
        rows = [["TEST_BEGIN", "10", "VISION"]]
        self.assertNotIn("would_sound", guided_report(rows))
        rows.append(["PROBE_RESULT", "120", "3"])
        result = guided_report(rows)
        self.assertEqual((result["probe_frames"], result["would_sound"]), (120, 3))
        self.assertEqual(result["trials"], [])

    def test_retrigger_and_duplicate(self):
        r = summarize("""
SPACE 1 60 0 DOWN 1 OK 1000
SPACE 2 60 0 UP 1 END 2000
SPACE 3 60 0 DOWN 2 OK 3000
ON 3 60 0 0 2 3160 PRESS
ON 4 60 0 0 2 4090 PRESS
SPACE 5 60 0 UP 2 END 5000
OFF 5 60 0 0 2 5070 RELEASE
""")
        self.assertEqual((r["space_matched"], r["space_without_on"], r["duplicate_on"]), (1, 1, 1))
        self.assertEqual(r["space_to_on_ms_median"], .16)
        self.assertEqual(r["space_to_on_ms_p95"], .16)
        self.assertEqual(r["manual_off_missing"], 0)

    def test_invalid_wrong_and_late(self):
        r = summarize("""
SPACE 1 -1 0 DOWN 1 NO_HAND 1000
SPACE 2 -1 0 UP 1 END 2000
SPACE 3 60 0 DOWN 2 OK 3000
ON 4 61 0 0 2 4000 PRESS
SPACE 5 60 0 CANCEL 2 END 5000
ON 6 60 0 0 2 6000 PRESS
ON 7 64 0 0
""")
        self.assertEqual(r["space_rejected"], {"NO_HAND": 1})
        self.assertEqual((r["space_without_on"], r["wrong_pitch_on"], r["on_without_space"]), (1, 1, 2))
        self.assertEqual(r["untagged_on"], 1)
        self.assertIsNone(r["space_to_on_ms_median"])

    def test_single_hand_log(self):
        with TemporaryDirectory() as directory:
            path = Path(directory) / "trace.log"
            path.write_text("INDEX 1 1 0 1 OK\nINDEX 2 1 0 1 OUTSIDE\nINDEX 3 2 1 1 OK\nINDEX 4 1 -1 0 NO_RIGHT\nINDEX 5")
            r = analyze(path)
            self.assertEqual(r["index_states"], {"OK": 2, "OUTSIDE": 1, "NO_RIGHT": 1})
            self.assertEqual(r["single_slot0_key_frames"], 1)

    def test_camera_and_space_are_separate(self):
        rows = [line.split() for line in """
TEST_BEGIN 1 1 1 1 0 VISION
VISION 2 60 2 DOWN 1 OK 2000
ON 35 60 0 2 1 35100 CAMERA
VISION 55 60 55 UP 1 END 55000
OFF 89 60 0 55 1 89100 RELEASE
SPACE 105 61 91 DOWN 2 OK 105000
ON 105 61 0 91 2 105123 PRESS
SPACE 109 61 91 UP 2 END 109000
OFF 109 61 0 91 2 109007 RELEASE
""".strip().splitlines()]
        a, b = space_report(rows), vision_report(rows)
        self.assertEqual((a["space_matched"], a["on_without_space"], a["space_to_on_ms_median"]), (1, 0, .123))
        self.assertEqual((b["matched"], b["extra_on"], b["frame_to_on_ms_median"]), (1, 0, 33.1))
        self.assertEqual(guided_report(rows)["source"], "VISION")

    def test_contact_evidence(self):
        rows = [line.split() for line in ("LIFT 100", "CONTACT 100 60 75 1 4.1",
                                          "CONTACT 200 61 -1 0 3", "CONTACT 201")]
        r = vision_report(rows)
        self.assertEqual((r["contacts"], r["side_confirmed"], r["primary_only"]), (2, 1, 1))
        self.assertEqual(r["side_gap_ms_median"], 25)
        self.assertIsNone(r["dynamic_hits"])
        rows.extend([["CYCLE", "100", "1"], ["CYCLE", "101", "1"], ["CYCLE", "200", "0"]])
        self.assertEqual(vision_report(rows)["dynamic_hits"], 1)
        self.assertEqual(vision_report([["LIFT", "0"]])["contacts"], 0)

    def test_camera_waiting_for_hand(self):
        rows = [line.split() for line in ("SIM 11 8 0 80 -1 -1 0", "PIPE 11 1 32 2", "INDEX 11 0 -1 1 NO_HAND")]
        v = vision_report(rows)
        self.assertEqual(v["matched"], 0)
        self.assertEqual(v["pipeline_ms"]["inference"]["median"], 32)
        rows[0][2] = "7"
        self.assertIsNone(vision_report(rows))

    def test_pipeline(self):
        rows = [line.split() for line in ("LIFT 10", "PIPE 10 2 31 3", "PIPE 11 4 33 5",
                                           "PIPE 12 4", "PIPE 13 9 -1 90", "BLOCK 10 DEPTH_UNCONFIRMED")]
        r = vision_report(rows)
        self.assertEqual(r["pipeline_ms"]["inference"], {"median": 32, "p95": 33})
        self.assertEqual(r["pipeline_ms"]["dispatch"]["median"], 4)
        self.assertEqual(r["blocked_depth"], 1)

    def test_guided_progress(self):
        self.assertIsNone(guided_report([["SPACE"]]))
        rows = [s.split() for s in ("TEST_BEGIN 1 1 1 1 0", "TEST_TRIAL 1 4 2 61 60 60 50 1 0 0 0 0",
                                   "TEST_TRIAL 2 4", "TEST_RESULT PARTIAL attempts=1")]
        self.assertEqual(guided_report(rows)["status"], "IN_PROGRESS")
        rows[-1].extend(["wrong=1", "p95_us=50"])
        g = guided_report(rows)
        self.assertEqual((g["status"], g["summary"]["wrong"]), ("PARTIAL", 1))
        self.assertEqual([r["target"] for r in g["trials"]], [61])

    def test_legacy_and_live_snapshot(self):
        r = summarize("SPACE 1 52 0\nON 1 52 0 0\nSPACE 2 60 0 DOWN 1 OK 2000")
        self.assertEqual((r["legacy_space_rows"], r["space_pending"], r["space_without_on"]), (1, 1, 0))


if __name__ == "__main__":
    unittest.main()
