"""tools/tamper.py tests: every tamper mode must be caught by host/verify.py,
on the right line. Logs come from build/linux/chaincat (same C core as
auditlogd). Run: make test"""
import os
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "host"))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import tamper  # noqa: E402
import verify  # noqa: E402
from test_verify import CHAINCAT, make_log  # noqa: E402

TAMPER = os.path.join(ROOT, "tools", "tamper.py")
VERIFY = os.path.join(ROOT, "host", "verify.py")


def kinds_at(probs):
    return [(p["line"], p["kind"]) for p in probs]


class TamperModeTests(unittest.TestCase):
    """Function-level: each mode, checked against verify.verify()."""

    @classmethod
    def setUpClass(cls):
        if not os.path.exists(CHAINCAT):
            raise unittest.SkipTest("build/linux/chaincat missing - run make first")

    def setUp(self):
        self.lines = make_log()  # 7 records, seq 1..7 on lines 1..7; seq 4 is the ALARM
        self.assertEqual(verify.verify(self.lines)[1], [])

    def test_edit_kv_hash_mismatch_on_exact_line(self):
        out, _ = tamper.edit(self.lines, 4, assignments=["value=4.10", "z=0.4"])
        self.assertIn("value=4.10 z=0.4", out[3])
        self.assertEqual(out[:3] + out[4:], self.lines[:3] + self.lines[4:])
        _, probs = verify.verify(out)
        self.assertEqual(kinds_at(probs), [(4, "HASH_MISMATCH")])

    def test_edit_whole_msg_with_special_chars_still_parses(self):
        out, _ = tamper.edit(self.lines, 4, new_msg='all "fine" \\ ok\n')
        rec, _ = verify.parse_line(out[3])
        self.assertIsNotNone(rec, "edited line must stay well-formed so the edit, not the format, is caught")
        self.assertEqual(rec["msg"], 'all "fine" \\ ok\n')
        self.assertEqual(kinds_at(verify.verify(out)[1]), [(4, "HASH_MISMATCH")])

    def test_edit_rehash_breaks_chain_on_next_record(self):
        out, _ = tamper.edit(self.lines, 4, assignments=["value=4.10"], rehash=True)
        _, probs = verify.verify(out)
        self.assertEqual(kinds_at(probs), [(5, "CHAIN_BREAK")])

    def test_edit_last_record_rehash_is_the_limit(self):
        # Honest limitation: re-hashing the LAST record leaves nothing after it to
        # break, so the chain alone cannot catch it. Catching it needs the head hash
        # recorded elsewhere (e.g. the /dev/auditlog status line).
        out, _ = tamper.edit(self.lines, 7, new_msg="x", rehash=True)
        recs, probs = verify.verify(out)
        self.assertEqual(probs, [])
        self.assertNotEqual(verify.summarize(recs)["head"], verify.summarize(verify.verify(self.lines)[0])["head"])

    def test_delete_one(self):
        out, _ = tamper.delete(self.lines, 4)
        self.assertEqual(len(out), 6)
        _, probs = verify.verify(out)
        self.assertEqual(kinds_at(probs), [(4, "CHAIN_BREAK"), (4, "SEQ_GAP")])

    def test_delete_several(self):
        out, _ = tamper.delete(self.lines, 3, count=3)
        self.assertEqual(len(out), 4)
        _, probs = verify.verify(out)
        self.assertEqual(kinds_at(probs), [(3, "CHAIN_BREAK"), (3, "SEQ_GAP")])

    def test_delete_genesis(self):
        out, _ = tamper.delete(self.lines, 1)
        _, probs = verify.verify(out)
        self.assertEqual(kinds_at(probs), [(1, "CHAIN_BREAK"), (1, "SEQ_GAP")])

    def test_reorder_adjacent(self):
        out, _ = tamper.reorder(self.lines, 3)
        _, probs = verify.verify(out)
        self.assertEqual(kinds_at(probs)[0], (3, "CHAIN_BREAK"))
        self.assertIn((3, "SEQ_GAP"), kinds_at(probs))

    def test_reorder_distant(self):
        out, _ = tamper.reorder(self.lines, 2, other=6)
        _, probs = verify.verify(out)
        self.assertEqual(probs[0]["line"], 2)
        self.assertIn((2, "CHAIN_BREAK"), kinds_at(probs))
        self.assertIn((6, "CHAIN_BREAK"), kinds_at(probs))

    def test_errors(self):
        with self.assertRaises(tamper.TamperError):
            tamper.edit(self.lines, 99, new_msg="x")
        with self.assertRaises(tamper.TamperError):
            tamper.delete(self.lines, 6, count=5)
        with self.assertRaises(tamper.TamperError):
            tamper.reorder(self.lines, 3, other=3)
        with self.assertRaises(tamper.TamperError):
            tamper.set_kv("a=1", ["novalue"])

    def test_set_kv(self):
        self.assertEqual(tamper.set_kv("alarm_id=7 value=9.80 z=5.2", ["value=1"]), "alarm_id=7 value=1 z=5.2")
        self.assertEqual(tamper.set_kv("alarm_id=7", ["extra=1"]), "alarm_id=7 extra=1")


class TamperCliTests(unittest.TestCase):
    """End to end through the command line, as the demo video will run it."""

    @classmethod
    def setUpClass(cls):
        if not os.path.exists(CHAINCAT):
            raise unittest.SkipTest("build/linux/chaincat missing - run make first")

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.log = os.path.join(self.tmp.name, "audit.log")
        with open(self.log, "w", encoding="utf-8") as f:
            f.writelines(make_log())
        with open(self.log, encoding="utf-8") as f:
            self.original = f.read()
        self.bad = os.path.join(self.tmp.name, "bad.log")

    def run_py(self, *args):
        return subprocess.run([sys.executable] + list(args), capture_output=True, text=True)

    def check_mode(self, *tamper_args):
        r = self.run_py(TAMPER, *tamper_args)
        self.assertEqual(r.returncode, 0, r.stderr)
        with open(self.log, encoding="utf-8") as f:
            self.assertEqual(f.read(), self.original, "input must not change without --in-place")
        v = self.run_py(VERIFY, self.bad)
        self.assertEqual(v.returncode, 1, v.stdout)
        self.assertIn("CHAIN BROKEN", v.stdout)
        return v.stdout

    def test_cli_edit(self):
        out = self.check_mode("edit", self.log, "-o", self.bad, "--seq", "4", "--set", "value=4.10")
        self.assertIn("line 4 seq 4: HASH_MISMATCH", out)

    def test_cli_delete(self):
        out = self.check_mode("delete", self.log, "-o", self.bad, "--seq", "4")
        self.assertIn("CHAIN_BREAK", out)
        self.assertIn("SEQ_GAP", out)

    def test_cli_reorder(self):
        out = self.check_mode("reorder", self.log, "-o", self.bad, "--seq", "3", "--with", "4")
        self.assertIn("line 3 seq 4: CHAIN_BREAK", out)

    def test_cli_in_place_and_intact_original(self):
        self.assertEqual(self.run_py(VERIFY, self.log).returncode, 0)
        r = self.run_py(TAMPER, "delete", self.log, "--in-place", "--seq", "2")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.run_py(VERIFY, self.log).returncode, 1)

    def test_cli_errors(self):
        r = self.run_py(TAMPER, "edit", self.log, "-o", self.bad, "--seq", "99", "--msg", "x")
        self.assertEqual(r.returncode, 2)
        self.assertIn("no record with seq 99", r.stderr)
        self.assertFalse(os.path.exists(self.bad))
        r = self.run_py(TAMPER, "edit", self.log, "-o", self.bad, "--seq", "4")
        self.assertEqual(r.returncode, 2)  # argparse error: nothing to change


if __name__ == "__main__":
    unittest.main()
