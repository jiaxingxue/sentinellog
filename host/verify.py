#!/usr/bin/env python3
"""SentinelLog host verifier.

Checks a hash-chained audit log (docs/SPEC.md section 2), pinpoints tampering,
deletions and reordering, and optionally writes a self-contained HTML report.
Standard library only, so judges can run it anywhere with Python 3.8+.

Usage:
  python3 host/verify.py results/<run>/audit.log
  python3 host/verify.py results/<run>/audit.log --report report.html
  python3 host/verify.py results/<run>/audit.log --json
  python3 host/verify.py results/<run>/audit.log --report r.html --metrics results/<run>/metrics.csv
The report adds metrics.csv charts (host/metrics.py) when --metrics is given or
a metrics.csv sits next to the log (--no-metrics turns that off).
Exit code: 0 = chain intact, 1 = problems found, 2 = file error.
"""
import argparse
import hashlib
import html
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import metrics  # noqa: E402  (host/metrics.py)

GENESIS = "0" * 64
HKEY = ',"hash":"'
LINE_RE = re.compile(
    r'^\{"seq":(\d+),"ts_ns":(\d+),"src":"([A-Za-z0-9_.-]{1,31})","type":"([A-Za-z0-9_.-]{1,31})",'
    r'"msg":"((?:[^"\\]|\\.)*)","prev":"([0-9a-f]{64})","hash":"([0-9a-f]{64})"\}$'
)


def parse_line(line):
    """Return (record dict, body) or (None, None) if the line is malformed."""
    line = line.rstrip("\r\n")
    m = LINE_RE.match(line)
    if not m:
        return None, None
    idx = line.rfind(HKEY)
    body = line[:idx]
    seq, ts, src, typ, msg, prev, h = m.groups()
    try:
        msg = json.loads('"' + msg + '"')
    except ValueError:
        return None, None
    return {"seq": int(seq), "ts_ns": int(ts), "src": src, "type": typ, "msg": msg,
            "prev": prev, "hash": h}, body


def verify(lines):
    """Verify a list of log lines. Returns (records, problems)."""
    records, problems = [], []
    prev_hash, expected_seq, last_ts = GENESIS, 1, -1
    for lineno, raw in enumerate(lines, start=1):
        if not raw.strip():
            continue
        rec, body = parse_line(raw)
        if rec is None:
            problems.append({"line": lineno, "kind": "MALFORMED", "detail": "line does not match the record format"})
            continue
        rec["line"] = lineno
        calc = hashlib.sha256(body.encode("utf-8")).hexdigest()
        rec["ok"] = True
        if calc != rec["hash"]:
            problems.append({"line": lineno, "seq": rec["seq"], "kind": "HASH_MISMATCH",
                             "detail": "record content was altered after it was written"})
            rec["ok"] = False
        if rec["prev"] != prev_hash:
            problems.append({"line": lineno, "seq": rec["seq"], "kind": "CHAIN_BREAK",
                             "detail": "prev does not match the previous record's hash "
                                       "(record deleted, inserted or reordered before this line)"})
            rec["ok"] = False
        if rec["seq"] != expected_seq:
            problems.append({"line": lineno, "seq": rec["seq"], "kind": "SEQ_GAP",
                             "detail": "expected seq %d" % expected_seq})
            rec["ok"] = False
        if rec["ts_ns"] < last_ts:
            problems.append({"line": lineno, "seq": rec["seq"], "kind": "TIME_REVERSAL",
                             "detail": "timestamp earlier than previous record"})
            rec["ok"] = False
        records.append(rec)
        # Continue from what the record claims, so one edit is reported once, not cascaded.
        prev_hash = rec["hash"]
        expected_seq = rec["seq"] + 1
        last_ts = rec["ts_ns"]
    return records, problems


def kv(msg):
    """Parse 'a=1 b=x' into a dict."""
    out = {}
    for tok in msg.split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            out[k] = v
    return out


def summarize(records):
    alarms = [r for r in records if r["type"] == "ALARM"]
    lat = []
    for r in alarms:
        try:
            lat.append(float(kv(r["msg"]).get("latency_us", "nan")))
        except ValueError:
            pass
    lat = [x for x in lat if x == x]
    misses = 0
    for r in records:
        if r["type"] == "SAMPLE_SUMMARY":
            try:
                misses += int(kv(r["msg"]).get("deadline_miss", "0"))
            except ValueError:
                pass
    return {
        "records": len(records),
        "alarms": len(alarms),
        "triage": sum(1 for r in records if r["type"] == "TRIAGE"),
        "audit_gaps": sum(1 for r in records if r["type"] == "AUDIT_GAP"),
        "alarm_latency_us_max": max(lat) if lat else None,
        "alarm_latency_us_mean": (sum(lat) / len(lat)) if lat else None,
        "deadline_miss_total": misses,
        "head": records[-1]["hash"] if records else GENESIS,
    }


def svg_latency(records):
    pts = []
    for r in records:
        if r["type"] == "ALARM":
            try:
                pts.append(float(kv(r["msg"]).get("latency_us")))
            except (TypeError, ValueError):
                pass
    if not pts:
        return "<p>No alarm latency data.</p>"
    w, h, pad = 640, 200, 30
    top = max(pts) * 1.15 or 1.0
    bw = (w - 2 * pad) / len(pts)
    bars = "".join(
        '<rect x="%.1f" y="%.1f" width="%.1f" height="%.1f" fill="#2563eb"><title>alarm %d: %.1f us</title></rect>'
        % (pad + i * bw + 1, h - pad - (v / top) * (h - 2 * pad), max(bw - 2, 1), (v / top) * (h - 2 * pad), i + 1, v)
        for i, v in enumerate(pts))
    return ('<svg viewBox="0 0 %d %d" width="100%%" role="img" aria-label="Alarm latency per alarm">'
            '<line x1="%d" y1="%d" x2="%d" y2="%d" stroke="#888"/>%s'
            '<text x="%d" y="18" font-size="12">max %.1f &micro;s</text></svg>'
            % (w, h, pad, h - pad, w - pad, h - pad, bars, pad, max(pts)))


def html_report(path, records, problems, summary, metrics_html=""):
    esc = html.escape
    status = "INTACT" if not problems else "%d PROBLEM(S) FOUND" % len(problems)
    color = "#15803d" if not problems else "#b91c1c"
    bad_lines = {p.get("line") for p in problems}
    rows = "".join(
        "<tr%s><td>%d</td><td>%d</td><td>%s</td><td>%s</td><td>%s</td><td><code>%s</code></td></tr>"
        % (' class="bad"' if r["line"] in bad_lines else "", r["seq"], r["ts_ns"], esc(r["src"]),
           esc(r["type"]), esc(r["msg"]), r["hash"][:12])
        for r in records)
    prob = "".join("<li>line %s: <b>%s</b> - %s</li>" % (p.get("line"), p["kind"], esc(p["detail"]))
                   for p in problems) or "<li>None</li>"
    s = summary
    return """<!DOCTYPE html><html lang="en"><head><meta charset="utf-8">
<title>SentinelLog audit report</title>
<style>body{font-family:system-ui,sans-serif;max-width:960px;margin:2rem auto;padding:0 1rem;color:#111}
.status{font-size:1.4rem;font-weight:700;color:%s}table{border-collapse:collapse;width:100%%;font-size:.85rem}
td,th{border-bottom:1px solid #ddd;padding:4px 6px;text-align:left}tr.bad{background:#fee2e2}
.kpi{display:inline-block;margin:0 1.5rem 1rem 0}.kpi b{display:block;font-size:1.3rem}
%s</style></head><body>
<h1>SentinelLog audit report</h1><p>File: <code>%s</code></p>
<p class="status">Chain status: %s</p>
<div><span class="kpi"><b>%d</b>records</span><span class="kpi"><b>%d</b>alarms</span>
<span class="kpi"><b>%s</b>max alarm latency (&micro;s)</span><span class="kpi"><b>%d</b>deadline misses</span>
<span class="kpi"><b>%d</b>audit gaps</span></div>
<p>Head hash: <code>%s</code></p>
<h2>Problems</h2><ul>%s</ul>
<h2>Alarm latency (our software only)</h2>%s
%s
<h2>Records</h2><table><tr><th>seq</th><th>ts_ns</th><th>src</th><th>type</th><th>msg</th><th>hash</th></tr>%s</table>
<p><small>Metrics describe SentinelLog's own behaviour. They are not a benchmark of QNX or a comparison with any other OS.</small></p>
</body></html>""" % (color, metrics.CSS, esc(path), status, s["records"], s["alarms"],
                      "-" if s["alarm_latency_us_max"] is None else "%.1f" % s["alarm_latency_us_max"],
                      s["deadline_miss_total"], s["audit_gaps"], s["head"], prob, svg_latency(records), metrics_html, rows)


def main(argv=None):
    ap = argparse.ArgumentParser(description="Verify a SentinelLog hash-chained audit log.")
    ap.add_argument("log")
    ap.add_argument("--report", help="write an HTML report to this path")
    ap.add_argument("--json", action="store_true", help="print the result as JSON")
    ap.add_argument("--metrics", help="metrics.csv to chart (default: metrics.csv next to the log, if present)")
    ap.add_argument("--no-metrics", action="store_true", help="do not look for metrics.csv")
    a = ap.parse_args(argv)
    mpath = a.metrics
    if mpath is None and not a.no_metrics:
        sib = os.path.join(os.path.dirname(os.path.abspath(a.log)), "metrics.csv")
        mpath = sib if os.path.exists(sib) else None
    mseries, mbad = {}, 0
    if mpath:
        try:
            mseries, mbad = metrics.load(mpath)
        except OSError as e:
            print("error: %s" % e, file=sys.stderr)
            return 2
    try:
        with open(a.log, encoding="utf-8") as f:
            lines = f.readlines()
    except OSError as e:
        print("error: %s" % e, file=sys.stderr)
        return 2
    records, problems = verify(lines)
    summary = summarize(records)
    if a.report:
        with open(a.report, "w", encoding="utf-8") as f:
            f.write(html_report(a.log, records, problems, summary,
                                metrics.html_section(mseries, mbad, mpath) if mpath else ""))
    if a.json:
        out = {"ok": not problems, "summary": summary, "problems": problems}
        if mpath:
            out["metrics"] = metrics.summarize(mseries, mbad)
        print(json.dumps(out, indent=2))
    else:
        if problems:
            print("CHAIN BROKEN: %d problem(s)" % len(problems))
            for p in problems:
                print("  line %s seq %s: %s - %s" % (p.get("line"), p.get("seq", "?"), p["kind"], p["detail"]))
        else:
            print("CHAIN INTACT: %d records, head %s" % (summary["records"], summary["head"]))
    return 0 if not problems else 1


if __name__ == "__main__":
    sys.exit(main())
