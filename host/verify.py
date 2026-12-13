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
  python3 host/verify.py audit.log --expect-head "seq=42 head=<64 hex>"
  python3 host/verify.py audit.log --expect-head @results/<run>/run.log
The report adds metrics.csv charts (host/metrics.py) when --metrics is given or
a metrics.csv sits next to the log (--no-metrics turns that off).
--expect-head takes the status line read from /dev/auditlog (SPEC section 3),
or just the 64-hex head hash, or @FILE to use the last line of FILE that starts
"AUDITLOG_STATUS " (written to run.log at the end of a run). Without the flag,
a run.log next to the log is used the same way if it has such a line
(--no-expect-head turns that off). It catches what the chain alone cannot: records
deleted or rewritten at the END of the log. Record that line somewhere the
attacker can't change (e.g. the run log) before handing the file over.
Optional advisory triage (SPEC section 7): the output shows the triage mode from the
watchdog's CONFIG record, checks that the model hash in the CONFIG and TRIAGE records
matches SHA-256 of triage/triage_model.h (--triage-model to point elsewhere), and
flags TRIAGE records that appear while the mode is off.
Exit code: 0 = chain intact (and triage consistent), 1 = problems found, 2 = file error.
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


HEAD_RE = re.compile(r"^\s*(?:seq=(\d+)\s+)?(?:head=)?([0-9a-fA-F]{64})\s*$")


def parse_head(text):
    """Parse 'seq=<n> head=<hash>' (the /dev/auditlog status line) or a bare
    hash. Returns (seq or None, hash) or raises ValueError."""
    m = HEAD_RE.match(text)
    if not m:
        raise ValueError("expected 'seq=<n> head=<64 hex>' or a 64-hex hash")
    return (int(m.group(1)) if m.group(1) else None), m.group(2).lower()


STATUS_PREFIX = "AUDITLOG_STATUS "


def head_from_runlog(path):
    """Last 'AUDITLOG_STATUS seq=<n> head=<hash>' line in a run.log, parsed.
    Returns None if the file has no such line; raises ValueError if the last
    one is malformed (a damaged anchor must not be silently ignored)."""
    found = None
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if line.startswith(STATUS_PREFIX):
                found = line[len(STATUS_PREFIX):]
    if found is None:
        return None
    return parse_head(found)


def check_head(records, expected_seq, expected_hash):
    """Compare the log's last record with an independently recorded head.
    Returns a list of problems (empty if they match)."""
    last = records[-1] if records else None
    got_seq = last["seq"] if last else 0
    got_hash = last["hash"] if last else GENESIS
    where = {"line": last["line"], "seq": got_seq} if last else {"line": None}
    probs = []
    if expected_seq is not None and got_seq != expected_seq:
        kind = "TRUNCATED" if got_seq < expected_seq else "EXTRA_RECORDS"
        probs.append(dict(where, kind=kind, detail="log ends at seq %d but the recorded head is seq %d"
                                                     % (got_seq, expected_seq)))
    if got_hash != expected_hash:
        probs.append(dict(where, kind="HEAD_MISMATCH",
                          detail="last record's hash does not match the recorded head "
                                 "(records at the end were deleted, added or rewritten)"))
    return probs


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


DEFAULT_MODEL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "triage", "triage_model.h")


def model_sha12(path):
    """First 12 hex of SHA-256 of the committed model file, or None if it is not there."""
    try:
        with open(path, "rb") as f:
            return hashlib.sha256(f.read()).hexdigest()[:12]
    except OSError:
        return None


def triage_check(records, model_path=DEFAULT_MODEL):
    """SPEC 7.3/7.4: triage mode, model hash, and TRIAGE records while the mode is off.
    A chain can hold several runs (a demo with and without triage, or a resumed chain): each
    "CONFIG triage=..." record starts a segment, and each TRIAGE record is checked against the
    latest one before it. Returns (info dict, problems). Labels are advisory; this checks consistency."""
    problems = []
    want = model_sha12(model_path)
    segments = []          # [{"mode", "model", "line", "records"}]
    cur = None
    tri = []
    classes = {}
    for r in records:
        if r["type"] == "CONFIG" and r["msg"].startswith("triage="):
            k = kv(r["msg"])
            cur = {"mode": k.get("triage"), "model": k.get("model"), "line": r["line"], "records": 0}
            segments.append(cur)
            if cur["mode"] == "on" and want is not None and cur["model"] != want:
                problems.append({"line": r["line"], "seq": r["seq"], "kind": "TRIAGE_MODEL_MISMATCH",
                                 "detail": "CONFIG model=%s but %s has sha256 %s" % (cur["model"], model_path, want)})
        elif r["type"] == "TRIAGE":
            k = kv(r["msg"])
            tri.append(r)
            classes[k.get("class", "?")] = classes.get(k.get("class", "?"), 0) + 1
            if cur is None:
                continue   # no mode recorded (older logs): nothing to check against
            cur["records"] += 1
            if cur["mode"] == "off":
                problems.append({"line": r["line"], "seq": r["seq"], "kind": "TRIAGE_WHILE_OFF",
                                 "detail": "TRIAGE record in a run whose triage mode is off (CONFIG at line %d)"
                                 % cur["line"]})
            elif cur["mode"] == "on" and (k.get("model") != cur["model"] or
                                          (want is not None and k.get("model") != want)):
                problems.append({"line": r["line"], "seq": r["seq"], "kind": "TRIAGE_MODEL_MISMATCH",
                                 "detail": "TRIAGE model=%s, expected %s" % (k.get("model"), want or cur["model"])})
    us = []
    for r in tri:
        try:
            us.append(int(kv(r["msg"]).get("triage_us", "")))
        except ValueError:
            pass
    modes = [sg["mode"] for sg in segments]
    on_models = sorted({sg["model"] for sg in segments if sg["mode"] == "on"})
    info = {"mode": " -> ".join(modes) if modes else "not recorded",
            "model": on_models[0] if len(on_models) == 1 else (",".join(on_models) or None),
            "expected_model": want, "segments": segments,
            "records": len(tri), "classes": classes,
            "review_human": sum(1 for r in tri if "review=human" in r["msg"].split()),
            "triage_us_max": max(us) if us else None}
    return info, problems


def triage_text(info, problems):
    if "on" not in info["mode"].split(" -> ") and not info["records"]:
        return "triage: %s" % info["mode"]
    if problems:
        return "triage: PROBLEM - %d issue(s) (mode %s)" % (len(problems), info["mode"])
    return ("triage: %s, model %s matches triage/triage_model.h, %d advisory label(s) %s, review=human %d, "
            "max triage_us %s" % (info["mode"], info["model"], info["records"],
                                  " ".join("%s=%d" % kv_ for kv_ in sorted(info["classes"].items())) or "-",
                                  info["review_human"], info["triage_us_max"]))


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


def html_report(path, records, problems, summary, metrics_html="", triage_html=""):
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
%s
<h2>Records</h2><table><tr><th>seq</th><th>ts_ns</th><th>src</th><th>type</th><th>msg</th><th>hash</th></tr>%s</table>
<p><small>Metrics describe SentinelLog's own behaviour. They are not a benchmark of QNX or a comparison with any other OS.</small></p>
</body></html>""" % (color, metrics.CSS, esc(path), status, s["records"], s["alarms"],
                      "-" if s["alarm_latency_us_max"] is None else "%.1f" % s["alarm_latency_us_max"],
                      s["deadline_miss_total"], s["audit_gaps"], s["head"], prob, svg_latency(records), metrics_html, triage_html, rows)


def main(argv=None):
    ap = argparse.ArgumentParser(description="Verify a SentinelLog hash-chained audit log.")
    ap.add_argument("log")
    ap.add_argument("--report", help="write an HTML report to this path")
    ap.add_argument("--json", action="store_true", help="print the result as JSON")
    ap.add_argument("--metrics", help="metrics.csv to chart (default: metrics.csv next to the log, if present)")
    ap.add_argument("--no-metrics", action="store_true", help="do not look for metrics.csv")
    ap.add_argument("--expect-head", metavar="STATUS",
                    help="'seq=<n> head=<hash>' from /dev/auditlog, a bare hash, or @run.log; "
                         "default: run.log next to the log, if it has an AUDITLOG_STATUS line")
    ap.add_argument("--no-expect-head", action="store_true", help="do not look for run.log")
    ap.add_argument("--triage-model", default=DEFAULT_MODEL,
                    help="model file whose sha256 TRIAGE/CONFIG records must carry (default: triage/triage_model.h)")
    a = ap.parse_args(argv)
    expected, head_src = None, None
    try:
        if a.expect_head is not None and a.expect_head.startswith("@"):
            head_src = a.expect_head[1:]
            expected = head_from_runlog(head_src)
            if expected is None:
                raise ValueError("no line starting %r in %s" % (STATUS_PREFIX, head_src))
        elif a.expect_head is not None:
            head_src, expected = "command line", parse_head(a.expect_head)
        elif not a.no_expect_head:
            sib = os.path.join(os.path.dirname(os.path.abspath(a.log)), "run.log")
            if os.path.exists(sib):
                expected = head_from_runlog(sib)
                head_src = sib if expected else None
    except (OSError, ValueError) as e:
        print("error: --expect-head: %s" % e, file=sys.stderr)
        return 2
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
    if expected is not None:
        problems += check_head(records, *expected)
    summary = summarize(records)
    tinfo, tprob = triage_check(records, a.triage_model)
    if a.report:
        with open(a.report, "w", encoding="utf-8") as f:
            f.write(html_report(a.log, records, problems, summary,
                                metrics.html_section(mseries, mbad, mpath) if mpath else "",
                                "<h2>Advisory triage</h2><p>%s</p><p><small>Triage labels are advisory hints for human "
                                "review, not a diagnosis. They never suppress, delay or change an alarm.</small></p>%s"
                                % (html.escape(triage_text(tinfo, tprob)),
                                   "".join("<p>%s - %s</p>" % (p["kind"], html.escape(p["detail"])) for p in tprob))))
    if a.json:
        out = {"ok": not problems and not tprob, "summary": summary, "problems": problems,
               "triage": dict(tinfo, problems=tprob)}
        if mpath:
            out["metrics"] = metrics.summarize(mseries, mbad)
        out["head_check"] = None if expected is None else {"source": head_src, "seq": expected[0], "head": expected[1]}
        print(json.dumps(out, indent=2))
    else:
        if problems:
            print("CHAIN BROKEN: %d problem(s)" % len(problems))
            for p in problems:
                print("  line %s seq %s: %s - %s" % (p.get("line"), p.get("seq", "?"), p["kind"], p["detail"]))
        else:
            print("CHAIN INTACT: %d records, head %s" % (summary["records"], summary["head"]))
        print("head check: %s" % ("against %s" % head_src if expected is not None
                                   else "not done (no --expect-head and no AUDITLOG_STATUS in run.log)"))
        print(triage_text(tinfo, tprob))
        for p in tprob:
            print("  line %s seq %s: %s - %s" % (p.get("line"), p.get("seq", "?"), p["kind"], p["detail"]))
    return 0 if not problems and not tprob else 1


if __name__ == "__main__":
    sys.exit(main())
