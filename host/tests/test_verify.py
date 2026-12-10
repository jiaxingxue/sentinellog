"""Host verifier tests. Uses build/linux/chaincat (the same C core as auditlogd)
to produce logs, so C and Python are cross-checked. Run: make test"""
import os
import subprocess
import sys
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "host"))
import verify  # noqa: E402

CHAINCAT = os.path.join(ROOT, "build", "linux", "chaincat")

EVENTS = (
    "auditlogd|BOOT|auditlogd start pid=1\n"
    "watchdog|CONFIG|ewma_alpha=0.05 z_thresh=4.0\n"
    "watchdog|SAMPLE_SUMMARY|n=100 mean=4.02 max_z=1.1 deadline_miss=0\n"
    "watchdog|ALARM|alarm_id=1 value=9.80 z=5.2 latency_us=41\n"
    "triage|TRIAGE|alarm_id=1 class=EXCURSION conf=0.93 model=abc123def456\n"
    "watchdog|ALARM_CLEAR|alarm_id=1\n"
    'watchdog|SAMPLE_SUMMARY|n=100 mean=4.05 max_z=0.9 deadline_miss=0 note="quoted" \\ back\n'
)


def make_log():
    out = subprocess.run([CHAINCAT, "--fake-time"], input=EVENTS, capture_output=True, text=True, check=True)
    return out.stdout.splitlines(keepends=True)


class VerifyTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not os.path.exists(CHAINCAT):
            raise unittest.SkipTest("build/linux/chaincat missing - run make first")

    def test_intact_chain(self):
        recs, probs = verify.verify(make_log())
        self.assertEqual(probs, [])
        self.assertEqual(len(recs), 7)
        s = verify.summarize(recs)
        self.assertEqual(s["alarms"], 1)
        self.assertEqual(s["alarm_latency_us_max"], 41.0)

    def test_edit_detected_on_exact_line(self):
        lines = make_log()
        lines[3] = lines[3].replace("value=9.80", "value=4.10")
        _, probs = verify.verify(lines)
        self.assertEqual([(p["line"], p["kind"]) for p in probs], [(4, "HASH_MISMATCH")])

    def test_deletion_detected(self):
        lines = make_log()
        del lines[3]
        _, probs = verify.verify(lines)
        kinds = {p["kind"] for p in probs}
        self.assertIn("CHAIN_BREAK", kinds)
        self.assertIn("SEQ_GAP", kinds)
        self.assertEqual(probs[0]["line"], 4)

    def test_reorder_detected(self):
        lines = make_log()
        lines[2], lines[3] = lines[3], lines[2]
        _, probs = verify.verify(lines)
        self.assertTrue(any(p["kind"] == "CHAIN_BREAK" for p in probs))

    def test_malformed_line(self):
        lines = make_log()
        lines.insert(2, "not a record\n")
        _, probs = verify.verify(lines)
        self.assertEqual(probs[0]["kind"], "MALFORMED")

    def test_report_renders(self):
        recs, probs = verify.verify(make_log())
        page = verify.html_report("x.log", recs, probs, verify.summarize(recs))
        self.assertIn("Chain status: INTACT", page)
        self.assertIn("<svg", page)


if __name__ == "__main__":
    unittest.main()
