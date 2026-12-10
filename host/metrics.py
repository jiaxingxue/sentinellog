#!/usr/bin/env python3
"""SentinelLog metrics: parse metrics.csv and draw the report charts.

metrics.csv (docs/SPEC.md sections 5 and 6) has the header `ts_ns,metric,value`
and one row per measurement of OUR OWN software:
  alarm_latency_us  time from the sample timestamp to the alarm being raised
  deadline_miss     periods where the sampler woke more than 1 period late
  triage_us         time per triage inference (optional add-on)
These are not benchmarks of QNX and must never be compared with another OS.

Standard library only (Python 3.8+), like verify.py.

Usage:
  python3 host/metrics.py results/<run>/metrics.csv          # summary table
  python3 host/metrics.py results/<run>/metrics.csv --json
The charts appear in the verify.py HTML report (verify.py --metrics ...).
"""
import argparse
import csv
import json
import math
import sys

LATENCY = "alarm_latency_us"
MISS = "deadline_miss"

W, H = 640, 220                       # chart viewBox
PL, PR, PT, PB = 52, 16, 28, 34       # plot padding: left, right, top, bottom


def parse(lines):
    """Parse metrics.csv lines. Returns ({metric: [(ts_ns, value), ...]}, bad_rows).
    A header row is optional; blank lines are skipped; any other unreadable row
    is counted in bad_rows (and never silently turned into a number)."""
    series, bad = {}, 0
    for row in csv.reader(lines):
        if not row or not "".join(row).strip():
            continue
        if [c.strip() for c in row] == ["ts_ns", "metric", "value"]:
            continue
        try:
            if len(row) != 3:
                raise ValueError
            ts, name, val = int(row[0]), row[1].strip(), float(row[2])
            if not name or not math.isfinite(val):
                raise ValueError
        except ValueError:
            bad += 1
            continue
        series.setdefault(name, []).append((ts, val))
    for pts in series.values():
        pts.sort(key=lambda p: p[0])
    return series, bad


def load(path):
    with open(path, encoding="utf-8", newline="") as f:
        return parse(f)


def percentile(sorted_vals, q):
    """Nearest-rank percentile (q in 0..100) of an already sorted list."""
    if not sorted_vals:
        return None
    k = max(1, int(math.ceil(q / 100.0 * len(sorted_vals))))
    return sorted_vals[k - 1]


def stats(points):
    vals = sorted(v for _, v in points)
    if not vals:
        return {"n": 0}
    return {"n": len(vals), "min": vals[0], "mean": sum(vals) / len(vals),
            "p50": percentile(vals, 50), "p99": percentile(vals, 99), "max": vals[-1],
            "sum": sum(vals)}


def summarize(series, bad_rows=0):
    out = {name: stats(pts) for name, pts in sorted(series.items())}
    allts = [t for pts in series.values() for t, _ in pts]
    return {"metrics": out, "bad_rows": bad_rows,
            "duration_s": (max(allts) - min(allts)) / 1e9 if allts else 0.0}


# ---------------------------------------------------------------- charts (SVG)

def _nice_ceiling(x):
    """Smallest 1/2/5 x 10^k that is >= x (and > 0)."""
    if x <= 0:
        return 1.0
    e = 10 ** math.floor(math.log10(x))
    for m in (1, 2, 5, 10):
        if m * e >= x:
            return m * e
    return 10 * e


def _fmt(v):
    return ("%d" % v) if float(v).is_integer() else ("%.1f" % v)


def _frame(ytop, xmax_s, ylabel, aria, inner):
    """Axes, recessive grid and labels around `inner` SVG marks."""
    pw, ph = W - PL - PR, H - PT - PB
    grid = []
    for i in range(5):
        v = ytop * i / 4
        y = PT + ph - ph * i / 4
        grid.append('<line class="grid" x1="%d" y1="%.1f" x2="%d" y2="%.1f"/>'
                    '<text class="tick" x="%d" y="%.1f" text-anchor="end">%s</text>'
                    % (PL, y, W - PR, y, PL - 6, y + 4, _fmt(v)))
    xs = []
    for i in range(5):
        s = xmax_s * i / 4
        x = PL + pw * i / 4
        xs.append('<text class="tick" x="%.1f" y="%d" text-anchor="middle">%s s</text>' % (x, H - PB + 16, _fmt(round(s, 1))))
    return ('<svg class="chart" viewBox="0 0 %d %d" width="100%%" role="img" aria-label="%s">'
            '%s<line class="axis" x1="%d" y1="%d" x2="%d" y2="%d"/>%s'
            '<text class="tick" x="%d" y="%d">%s</text>'
            '<text class="tick" x="%d" y="%d" text-anchor="end">time since first metric</text>%s</svg>'
            % (W, H, aria, "".join(grid), PL, PT + ph, W - PR, PT + ph, "".join(xs),
               PL, PT - 12, ylabel, W - PR, H - 2, inner))


def svg_latency(points, t0=None, xmax=None):
    """Dot chart of alarm latency (us) over run time, with a dashed p99 line.
    Each dot has a hover tooltip (<title>) on a hit target larger than the dot."""
    if not points:
        return '<p class="empty">No <code>%s</code> rows in metrics.csv.</p>' % LATENCY
    t0 = points[0][0] if t0 is None else t0
    s = stats(points)
    if xmax is None:
        xmax = max(_nice_ceiling((points[-1][0] - t0) / 1e9), 1.0)
    ytop = _nice_ceiling(s["max"] * 1.1)
    pw, ph = W - PL - PR, H - PT - PB
    X = lambda ts: PL + pw * ((ts - t0) / 1e9) / xmax  # noqa: E731
    Y = lambda v: PT + ph - ph * v / ytop  # noqa: E731
    dots = "".join(
        '<g class="pt"><circle class="hit" cx="%.1f" cy="%.1f" r="9"/><circle class="dot" cx="%.1f" cy="%.1f" r="4"/>'
        '<title>%s us at %.3f s</title></g>'
        % (X(t), Y(v), X(t), Y(v), _fmt(v), (t - t0) / 1e9) for t, v in points)
    y99 = Y(s["p99"])
    ref = ('<line class="ref" x1="%d" y1="%.1f" x2="%d" y2="%.1f"/>'
           '<text class="tick" x="%d" y="%.1f" text-anchor="end">p99 %s us</text>'
           % (PL, y99, W - PR, y99, W - PR, y99 - 5, _fmt(s["p99"])))
    return _frame(ytop, xmax, "alarm latency (us)",
                  "Alarm latency per alarm over time; %d alarms, max %s us, p99 %s us"
                  % (s["n"], _fmt(s["max"]), _fmt(s["p99"])), ref + dots)


def bucket(points, t0, t_end, max_bars=120):
    """Sum values into equal time buckets (1 s, widened so there are at most
    max_bars). Returns (bucket_seconds, [sum per bucket])."""
    span = max((t_end - t0) / 1e9, 1e-9)
    size = 1.0
    while span / size > max_bars:
        size *= 2
    n = int(math.floor(span / size)) + 1
    sums = [0.0] * n
    for t, v in points:
        sums[min(int(((t - t0) / 1e9) / size), n - 1)] += v
    return size, sums


def _bar(x, y0, w, hgt):
    """Bar with 4px rounded top corners, square on the baseline."""
    r = min(4.0, w / 2, hgt)
    top = y0 - hgt
    return ('M%.1f %.1fV%.1fQ%.1f %.1f %.1f %.1fH%.1fQ%.1f %.1f %.1f %.1fV%.1fZ'
            % (x, y0, top + r, x, top, x + r, top, x + w - r, x + w, top, x + w, top + r, y0))


def svg_deadline_miss(points, t0=None, t_end=None):
    """Bars: deadline misses per time bucket (sum of deadline_miss values)."""
    if not points:
        return '<p class="empty">No <code>%s</code> rows in metrics.csv.</p>' % MISS
    t0 = points[0][0] if t0 is None else t0
    t_end = points[-1][0] if t_end is None else t_end
    size, sums = bucket(points, t0, t_end)
    total = sum(sums)
    ytop = max(4, int(math.ceil(_nice_ceiling(max(sums)) / 4.0)) * 4)  # counts: whole-number ticks
    pw, ph = W - PL - PR, H - PT - PB
    xmax = size * len(sums)
    slot = pw / len(sums)
    bw = max(slot - 2, 1)  # 2px surface gap between adjacent bars
    y0 = PT + ph
    bars = []
    for i, v in enumerate(sums):
        x = PL + i * slot + (slot - bw) / 2
        tip = "<title>%s miss(es) in %s-%s s</title>" % (_fmt(v), _fmt(i * size), _fmt((i + 1) * size))
        hit = '<rect class="hit" x="%.1f" y="%d" width="%.1f" height="%d"/>' % (PL + i * slot, PT, slot, ph)
        mark = '<path class="bar" d="%s"/>' % _bar(x, y0, bw, ph * v / ytop) if v > 0 else ""
        bars.append('<g class="pt">%s%s%s</g>' % (hit, mark, tip))
    note = ""
    if total == 0:
        note = ('<text class="tick" x="%.1f" y="%.1f" text-anchor="middle">no deadline misses</text>'
                % (PL + pw / 2, PT + ph / 2))
    return _frame(ytop, xmax, "deadline misses per %s s" % _fmt(size),
                  "Deadline misses per %s second bucket; %s in total" % (_fmt(size), _fmt(total)),
                  "".join(bars) + note)


# The report is a light, printable compliance document (verify.py's page is light
# only), so the charts are light too rather than half-flipping in dark mode.
CSS = """.viz{color-scheme:light;--surface-1:#fff;--text-primary:#191919;--text-secondary:#666;--grid:#e5e5e5;--series-1:#257de0}
.viz{background:var(--surface-1);color:var(--text-primary)}
.chart .grid{stroke:var(--grid);stroke-width:1}.chart .axis{stroke:var(--text-secondary);stroke-width:1}
.chart .tick{fill:var(--text-secondary);font-size:11px}
.chart .ref{stroke:var(--text-secondary);stroke-width:1;stroke-dasharray:4 3}
.chart .dot{fill:var(--series-1);stroke:var(--surface-1);stroke-width:2}
.chart .bar{fill:var(--series-1)}.chart .hit{fill:transparent}
.chart .pt:hover .dot,.chart .pt:hover .bar{filter:brightness(1.25)}
.viz table.stats td,.viz table.stats th{text-align:right}.viz table.stats td:first-child,.viz table.stats th:first-child{text-align:left}"""


def html_section(series, bad_rows=0, source="metrics.csv"):
    """HTML fragment for the report: charts plus a stats table (the table is
    the accessible view of the same numbers)."""
    import html as _html
    allts = [t for pts in series.values() for t, _ in pts]
    t0, t_end = (min(allts), max(allts)) if allts else (0, 0)
    summ = summarize(series, bad_rows)
    # Both charts share one time axis: the deadline-miss buckets set its length.
    size, sums = bucket([], t0, t_end)
    xmax = size * len(sums)
    rows = "".join(
        "<tr><td><code>%s</code></td><td>%d</td>%s</tr>"
        % (_html.escape(name), st["n"],
           "".join("<td>%s</td>" % ("-" if st.get(k) is None else _fmt(round(st[k], 1)))
                   for k in ("min", "p50", "p99", "max", "sum")))
        for name, st in summ["metrics"].items()) or '<tr><td colspan="7">No rows.</td></tr>'
    warn = ('<p><b>%d row(s) in %s could not be read and were skipped.</b></p>' % (bad_rows, _html.escape(source))
            if bad_rows else "")
    return ('<section class="viz"><h2>Metrics from <code>%s</code></h2>%s'
            '<p>Run span %.1f s. Metrics describe SentinelLog\'s own behaviour only.</p>'
            '<h3>Alarm latency per alarm</h3>%s'
            '<h3>Deadline misses over time</h3>%s'
            '<h3>Summary</h3><table class="stats"><tr><th>metric</th><th>n</th><th>min</th><th>p50</th>'
            '<th>p99</th><th>max</th><th>sum</th></tr>%s</table></section>'
            % (_html.escape(source), warn, summ["duration_s"],
               svg_latency(series.get(LATENCY, []), t0, xmax),
               svg_deadline_miss(series.get(MISS, []), t0, t_end), rows))


def main(argv=None):
    ap = argparse.ArgumentParser(description="Summarize a SentinelLog metrics.csv (our own software only).")
    ap.add_argument("csv")
    ap.add_argument("--json", action="store_true")
    a = ap.parse_args(argv)
    try:
        series, bad = load(a.csv)
    except OSError as e:
        print("error: %s" % e, file=sys.stderr)
        return 2
    s = summarize(series, bad)
    if a.json:
        print(json.dumps(s, indent=2))
        return 0
    print("%-18s %6s %10s %10s %10s %10s %10s" % ("metric", "n", "min", "p50", "p99", "max", "sum"))
    for name, st in s["metrics"].items():
        print("%-18s %6d %10.1f %10.1f %10.1f %10.1f %10.1f"
              % (name, st["n"], st["min"], st["p50"], st["p99"], st["max"], st["sum"]))
    print("span %.1f s, %d unreadable row(s)" % (s["duration_s"], bad))
    return 0


if __name__ == "__main__":
    sys.exit(main())
