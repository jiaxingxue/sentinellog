"""verify.py triage checks (docs/SPEC.md section 7.3/7.4): model hash match, mismatch, and TRIAGE
records while the mode is off. Logs come from build/linux/chaincat (same C core as auditlogd)."""
import contextlib
import io
import os
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "host"))
import verify  # noqa: E402

CHAINCAT = os.path.join(ROOT, "build", "linux", "chaincat")
SHA12 = verify.model_sha12(verify.DEFAULT_MODEL)


def run(events, *args):
    log = subprocess.run([CHAINCAT, "--fake-time"], input=events, capture_output=True, text=True,
                         check=True).stdout
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, "audit.log")
        with open(path, "w") as f:
            f.write(log)
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rc = verify.main([path, "--no-metrics", "--no-expect-head"] + list(args))
        return rc, buf.getvalue()


def events(mode_line, model):
    return ("auditlogd|BOOT|auditlogd start pid=1\n"
            "watchdog|CONFIG|ewma_alpha=0.05 z_thresh=5.0 z_clear=2.0 warmup=50\n" + mode_line +
            "watchdog|ALARM|alarm_id=1 value=5.53 z=15.0 latency_us=30\n"
            "triage|TRIAGE|alarm_id=1 class=TRANSIENT conf=1.00 model=%s triage_us=3\n"
            "watchdog|ALARM_CLEAR|alarm_id=1\n"
            "watchdog|ALARM|alarm_id=2 value=4.90 z=6.0 latency_us=28\n"
            "triage|TRIAGE|alarm_id=2 class=NOMINAL conf=0.55 model=%s triage_us=2 review=human\n" % (model, model))


class TriageVerifyTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not os.path.exists(CHAINCAT):
            raise unittest.SkipTest("build/linux/chaincat missing - run make first")
        if SHA12 is None:
            raise unittest.SkipTest("triage/triage_model.h missing")

    def test_hash_match(self):
        rc, out = run(events("watchdog|CONFIG|triage=on model=%s\n" % SHA12, SHA12))
        self.assertEqual(rc, 0, out)
        self.assertIn("CHAIN INTACT", out)
        self.assertIn("triage: on, model %s matches" % SHA12, out)
        self.assertIn("NOMINAL=1 TRANSIENT=1", out)
        self.assertIn("review=human 1", out)

    def test_hash_mismatch_in_config_and_records(self):
        rc, out = run(events("watchdog|CONFIG|triage=on model=000000000000\n", "000000000000"))
        self.assertEqual(rc, 1)
        self.assertIn("CHAIN INTACT", out)   # the chain is fine; the model is not the committed one
        self.assertEqual(out.count("TRIAGE_MODEL_MISMATCH"), 3)

    def test_record_model_differs_from_config(self):
        ev = events("watchdog|CONFIG|triage=on model=%s\n" % SHA12, SHA12).replace(
            "alarm_id=2 class=NOMINAL conf=0.55 model=%s" % SHA12, "alarm_id=2 class=NOMINAL conf=0.55 model=ffffffffffff")
        rc, out = run(ev)
        self.assertEqual(rc, 1)
        self.assertEqual(out.count("TRIAGE_MODEL_MISMATCH"), 1)

    def test_triage_records_while_off(self):
        rc, out = run(events("watchdog|CONFIG|triage=off\n", SHA12))
        self.assertEqual(rc, 1)
        self.assertEqual(out.count("TRIAGE_WHILE_OFF"), 2)

    def test_off_without_records_is_clean(self):
        ev = "".join(l + "\n" for l in events("watchdog|CONFIG|triage=off\n", SHA12).splitlines()
                     if "|TRIAGE|" not in l)
        rc, out = run(ev)
        self.assertEqual(rc, 0, out)
        self.assertIn("triage: off", out)

    def test_other_model_file(self):
        with tempfile.NamedTemporaryFile("w", suffix=".h", delete=False) as f:
            f.write("/* another model */\n")
        try:
            rc, out = run(events("watchdog|CONFIG|triage=on model=%s\n" % SHA12, SHA12), "--triage-model", f.name)
        finally:
            os.unlink(f.name)
        self.assertEqual(rc, 1)
        self.assertIn("TRIAGE_MODEL_MISMATCH", out)

    def test_json_and_report(self):
        with tempfile.TemporaryDirectory() as d:
            rep = os.path.join(d, "r.html")
            rc, out = run(events("watchdog|CONFIG|triage=on model=%s\n" % SHA12, SHA12), "--json", "--report", rep)
            self.assertEqual(rc, 0)
            self.assertIn('"mode": "on"', out)
            with open(rep) as f:
                html = f.read()
            self.assertIn("Advisory triage", html)
            self.assertIn("not a diagnosis", html)

    def test_off_then_on_in_one_chain_is_clean(self):
        # run-qemu-demo.sh --triage: the normal demo (triage off), then the -T replay, in one chain.
        off = "".join(l + "\n" for l in events("watchdog|CONFIG|triage=off\n", SHA12).splitlines()
                      if "|TRIAGE|" not in l)
        on = events("watchdog|CONFIG|triage=on model=%s\n" % SHA12, SHA12).split("\n", 1)[1]   # no 2nd BOOT
        rc, out = run(off + on)
        self.assertEqual(rc, 0, out)
        self.assertIn("triage: off -> on, model %s matches" % SHA12, out)

    def test_on_then_off_with_triage_records_is_flagged(self):
        on = events("watchdog|CONFIG|triage=on model=%s\n" % SHA12, SHA12)
        off = ("watchdog|CONFIG|triage=off\n"
               "watchdog|ALARM|alarm_id=1 value=5.53 z=15.0 latency_us=30\n"
               "triage|TRIAGE|alarm_id=1 class=TRANSIENT conf=1.00 model=%s triage_us=3\n" % SHA12)
        rc, out = run(on + off)
        self.assertEqual(rc, 1)
        self.assertEqual(out.count("TRIAGE_WHILE_OFF"), 1)   # only the record after the off CONFIG
        self.assertIn("mode on -> off", out)


if __name__ == "__main__":
    unittest.main()
