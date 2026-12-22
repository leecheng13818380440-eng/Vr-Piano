"""Offline regression for press identity, cancellations and timing."""
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from analyze_glove_log import analyze, guided_report, space_report


def summarize(text):
    return space_report([line.split() for line in text.strip().splitlines()])


class TestTrigger(unittest.TestCase):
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
