"""verify.py --expect-head: catches tampering at the END of the log, which the
chain alone cannot see. Run: make test"""
import hashlib
import os
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "host"))
import verify  # noqa: E402
from test_verify import CHAINCAT, make_log  # noqa: E402

VERIFY = os.path.join(ROOT, "host", "verify.py")


def rewrite_last(lines, new_msg):
    """Attacker rewrites the last record and recomputes its hash."""
    lines = list(lines)
    body = lines[-1][:lines[-1].rfind(verify.HKEY)]
    head, _, rest = body.partition('"msg":"')
    _, _, tail = rest.partition('","prev":')
    body = head + '"msg":"' + new_msg + '","prev":' + tail
    lines[-1] = body + ',"hash":"%s"}\n' % hashlib.sha256(body.encode()).hexdigest()
    return lines


class ExpectHeadTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not os.path.exists(CHAINCAT):
            raise unittest.SkipTest("build/linux/chaincat missing - run make first")

    def setUp(self):
        self.lines = make_log()
        recs, _ = verify.verify(self.lines)
        self.head = recs[-1]["hash"]
        self.status = "seq=7 head=%s\n" % self.head  # what reading /dev/auditlog returns

    def check(self, lines):
        recs, probs = verify.verify(lines)
        return probs + verify.check_head(recs, *verify.parse_head(self.status))

    def test_parse_head(self):
        self.assertEqual(verify.parse_head(self.status), (7, self.head))
        self.assertEqual(verify.parse_head(self.head.upper()), (None, self.head))
        self.assertEqual(verify.parse_head("head=" + self.head), (None, self.head))
        for bad in ("", "seq=7", "seq=x head=" + self.head, self.head[:-1]):
            with self.assertRaises(ValueError):
                verify.parse_head(bad)

    def test_intact_matches(self):
        self.assertEqual(self.check(self.lines), [])

    def test_tail_truncation_caught(self):
        lines = self.lines[:-2]
        self.assertEqual(verify.verify(lines)[1], [], "the chain alone cannot see this")
        kinds = [p["kind"] for p in self.check(lines)]
        self.assertEqual(kinds, ["TRUNCATED", "HEAD_MISMATCH"])

    def test_tail_rewrite_with_rehash_caught(self):
        lines = rewrite_last(self.lines, "nothing happened")
        self.assertEqual(verify.verify(lines)[1], [], "the chain alone cannot see this")
        probs = self.check(lines)
        self.assertEqual([(p["line"], p["kind"]) for p in probs], [(7, "HEAD_MISMATCH")])

    def test_appended_record_caught(self):
        out = subprocess.run([CHAINCAT, "--fake-time"], input="x|BOOT|a\n" * 8, capture_output=True,
                             text=True, check=True).stdout.splitlines(keepends=True)
        kinds = [p["kind"] for p in self.check(out)]
        self.assertIn("EXTRA_RECORDS", kinds)
        self.assertIn("HEAD_MISMATCH", kinds)

    def test_hash_only_skips_seq_check(self):
        recs, _ = verify.verify(self.lines[:-1])
        self.assertEqual([p["kind"] for p in verify.check_head(recs, None, self.head)], ["HEAD_MISMATCH"])

    def test_empty_log(self):
        self.assertEqual([p["kind"] for p in verify.check_head([], 7, self.head)], ["TRUNCATED", "HEAD_MISMATCH"])
        self.assertEqual(verify.check_head([], 0, verify.GENESIS), [])


class ExpectHeadCliTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not os.path.exists(CHAINCAT):
            raise unittest.SkipTest("build/linux/chaincat missing - run make first")

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.log = os.path.join(self.tmp.name, "audit.log")
        lines = make_log()
        with open(self.log, "w", encoding="utf-8") as f:
            f.writelines(lines[:-1])  # tail truncated
        self.status = "seq=7 head=%s" % verify.verify(lines)[0][-1]["hash"]

    def run_verify(self, *args):
        return subprocess.run([sys.executable, VERIFY, self.log] + list(args), capture_output=True, text=True)

    def test_without_flag_truncation_passes(self):
        self.assertEqual(self.run_verify().returncode, 0)

    def test_with_flag_truncation_fails(self):
        r = self.run_verify("--expect-head", self.status)
        self.assertEqual(r.returncode, 1)
        self.assertIn("TRUNCATED", r.stdout)
        self.assertIn("HEAD_MISMATCH", r.stdout)

    def write_runlog(self, *extra):
        path = os.path.join(self.tmp.name, "run.log")
        with open(path, "w", encoding="utf-8") as f:
            f.write("boot ok\n" + "".join(extra) + "done\n")
        return path

    def test_sibling_runlog_used_automatically(self):
        self.write_runlog("AUDITLOG_STATUS seq=3 head=%s\n" % ("0" * 64), "AUDITLOG_STATUS %s\r\n" % self.status)
        r = self.run_verify()
        self.assertEqual(r.returncode, 1, r.stdout)
        self.assertIn("TRUNCATED", r.stdout)
        self.assertIn("head check: against", r.stdout)
        self.assertEqual(self.run_verify("--no-expect-head").returncode, 0)

    def test_sibling_runlog_without_status_is_ignored(self):
        self.write_runlog("  AUDITLOG_STATUS not at column 0\n")
        r = self.run_verify()
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertIn("head check: not done", r.stdout)

    def test_explicit_runlog(self):
        other = os.path.join(self.tmp.name, "elsewhere.txt")
        with open(other, "w", encoding="utf-8") as f:
            f.write("AUDITLOG_STATUS %s\n" % self.status)
        r = self.run_verify("--expect-head", "@" + other, "--json")
        self.assertEqual(r.returncode, 1)
        self.assertIn('"TRUNCATED"', r.stdout)
        self.assertIn('"source": "%s"' % other, r.stdout)

    def test_explicit_runlog_without_status_is_an_error(self):
        path = self.write_runlog()
        r = self.run_verify("--expect-head", "@" + path)
        self.assertEqual(r.returncode, 2)
        self.assertIn("AUDITLOG_STATUS", r.stderr)

    def test_malformed_status_in_runlog_is_an_error(self):
        self.write_runlog("AUDITLOG_STATUS seq=7 head=zz\n")
        self.assertEqual(self.run_verify().returncode, 2)

    def test_bad_flag_value(self):
        r = self.run_verify("--expect-head", "nope")
        self.assertEqual(r.returncode, 2)
        self.assertIn("--expect-head", r.stderr)


if __name__ == "__main__":
    unittest.main()
