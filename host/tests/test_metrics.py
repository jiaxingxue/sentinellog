"""host/metrics.py tests and the verify.py --metrics report. Run: make test

The metrics.csv here is synthetic test input written by the test itself; it is
not a measurement and is never written to results/."""
import json
import os
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "host"))
import metrics  # noqa: E402
from test_verify import CHAINCAT, make_log  # noqa: E402

VERIFY = os.path.join(ROOT, "host", "verify.py")
S = 1000000000  # ns per second

CSV = [
    "ts_ns,metric,value\n",
    "%d,alarm_latency_us,41\n" % (5 * S),
    "%d,deadline_miss,0\n" % (5 * S),
    "%d,alarm_latency_us,38.5\n" % (6 * S),
    "%d,deadline_miss,2\n" % (7 * S + 1),
    "%d,deadline_miss,1\n" % (7 * S + 500000000),
    "%d,alarm_latency_us,55\n" % (9 * S),
    "\n",
    "%d,deadline_miss,0\n" % (10 * S),
]


class ParseTests(unittest.TestCase):
    def test_parse_and_stats(self):
        series, bad = metrics.parse(CSV)
        self.assertEqual(bad, 0)
        self.assertEqual(sorted(series), ["alarm_latency_us", "deadline_miss"])
        st = metrics.stats(series["alarm_latency_us"])
        self.assertEqual((st["n"], st["min"], st["max"], st["p50"]), (3, 38.5, 55.0, 41.0))
        self.assertEqual(metrics.stats(series["deadline_miss"])["sum"], 3.0)
        self.assertAlmostEqual(metrics.summarize(series)["duration_s"], 5.0)

    def test_bad_rows_counted_not_guessed(self):
        series, bad = metrics.parse(CSV + ["x,alarm_latency_us,1\n", "1,alarm_latency_us,nan\n",
                                           "1,,4\n", "1,deadline_miss\n", "2,deadline_miss,3,4\n"])
        self.assertEqual(bad, 5)
        self.assertEqual(metrics.stats(series["alarm_latency_us"])["n"], 3)

    def test_unsorted_input_is_sorted(self):
        series, _ = metrics.parse(["3,m,1\n", "1,m,2\n", "2,m,3\n"])
        self.assertEqual([t for t, _ in series["m"]], [1, 2, 3])

    def test_percentile_nearest_rank(self):
        vals = list(range(1, 101))
        self.assertEqual(metrics.percentile(vals, 50), 50)
        self.assertEqual(metrics.percentile(vals, 99), 99)
        self.assertEqual(metrics.percentile([7], 99), 7)
        self.assertIsNone(metrics.percentile([], 50))

    def test_bucket(self):
        size, sums = metrics.bucket([(0, 1), (S // 2, 1), (3 * S, 2)], 0, 3 * S)
        self.assertEqual(size, 1.0)
        self.assertEqual(sums, [2, 0, 0, 2])
        size, sums = metrics.bucket([(0, 1), (600 * S, 1)], 0, 600 * S, max_bars=120)
        self.assertLessEqual(len(sums), 120)
        self.assertEqual(sum(sums), 2)


class ChartTests(unittest.TestCase):
    def test_latency_chart(self):
        series, _ = metrics.parse(CSV)
        svg = metrics.svg_latency(series["alarm_latency_us"])
        self.assertTrue(svg.startswith("<svg"))
        self.assertEqual(svg.count('class="dot"'), 3)
        self.assertIn("p99 55 us", svg)
        self.assertIn("<title>55 us at 4.000 s</title>", svg)

    def test_deadline_chart(self):
        series, _ = metrics.parse(CSV)
        svg = metrics.svg_deadline_miss(series["deadline_miss"], 5 * S, 10 * S)
        self.assertIn("3 in total", svg)
        self.assertEqual(svg.count('class="bar"'), 1)  # only the 7-8 s bucket has misses
        self.assertIn("<title>3 miss(es) in 2-3 s</title>", svg)

    def test_zero_misses_says_so(self):
        svg = metrics.svg_deadline_miss([(0, 0), (S, 0)])
        self.assertIn("no deadline misses", svg)
        self.assertNotIn('class="bar"', svg)

    def test_empty_series(self):
        self.assertIn("No <code>alarm_latency_us</code> rows", metrics.svg_latency([]))
        self.assertIn("No <code>deadline_miss</code> rows", metrics.svg_deadline_miss([]))
        self.assertIn("No rows.", metrics.html_section({}))

    def test_section_escapes_names(self):
        page = metrics.html_section({"<b>x</b>": [(1, 1.0)]}, 2, "a<b>.csv")
        self.assertIn("&lt;b&gt;x&lt;/b&gt;", page)
        self.assertNotIn("<b>x</b>", page)
        self.assertIn("2 row(s) in a&lt;b&gt;.csv could not be read", page)


class VerifyMetricsCliTests(unittest.TestCase):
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
        self.csv = os.path.join(self.tmp.name, "metrics.csv")
        with open(self.csv, "w", encoding="utf-8") as f:
            f.writelines(CSV)
        self.report = os.path.join(self.tmp.name, "report.html")

    def run_verify(self, *args):
        return subprocess.run([sys.executable, VERIFY, self.log] + list(args), capture_output=True, text=True)

    def read_report(self):
        with open(self.report, encoding="utf-8") as f:
            return f.read()

    def test_sibling_metrics_csv_is_charted(self):
        r = self.run_verify("--report", self.report)
        self.assertEqual(r.returncode, 0, r.stderr)
        page = self.read_report()
        self.assertIn("Alarm latency per alarm", page)
        self.assertIn("Deadline misses over time", page)
        self.assertEqual(page.count('<svg class="chart"'), 2)

    def test_no_metrics_flag(self):
        self.run_verify("--report", self.report, "--no-metrics")
        self.assertNotIn("Deadline misses over time", self.read_report())

    def test_explicit_path_and_json(self):
        other = os.path.join(self.tmp.name, "other.csv")
        os.rename(self.csv, other)
        r = self.run_verify("--json", "--metrics", other)
        out = json.loads(r.stdout)
        self.assertEqual(out["metrics"]["metrics"]["deadline_miss"]["sum"], 3.0)
        self.assertEqual(out["metrics"]["metrics"]["alarm_latency_us"]["max"], 55.0)

    def test_missing_metrics_file_is_an_error(self):
        r = self.run_verify("--metrics", os.path.join(self.tmp.name, "nope.csv"))
        self.assertEqual(r.returncode, 2)

    def test_metrics_cli(self):
        r = subprocess.run([sys.executable, os.path.join(ROOT, "host", "metrics.py"), self.csv],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("alarm_latency_us", r.stdout)
        self.assertIn("span 5.0 s, 0 unreadable row(s)", r.stdout)


if __name__ == "__main__":
    unittest.main()
