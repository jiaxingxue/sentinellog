#!/usr/bin/env python3
"""SentinelLog tamper demo tool.

Makes a deliberately tampered copy of a hash-chained audit log (docs/SPEC.md
section 2) so the demo and the tests can show host/verify.py catching it.
It plays the attacker: it changes records the way someone with write access
to the log file might, without access to auditlogd.

Modes (records are chosen by their "seq" number, not by line number):
  edit     change one record's msg, e.g. hide an alarm by lowering its value
           (--rehash also recomputes that record's own hash, like a smarter
           attacker; verify.py then reports the break on the NEXT record)
  delete   remove one or more consecutive records
  reorder  swap two records

Examples:
  python3 tools/tamper.py edit    audit.log -o bad.log --seq 4 --set value=4.10
  python3 tools/tamper.py edit    audit.log -o bad.log --seq 4 --msg "all fine" --rehash
  python3 tools/tamper.py delete  audit.log -o bad.log --seq 4
  python3 tools/tamper.py reorder audit.log -o bad.log --seq 3 --with 4
  python3 host/verify.py bad.log

The input file is never changed unless --in-place is given.
Exit code: 0 = tampered copy written, 2 = usage or file error.
Standard library only (Python 3.8+). For demos and tests only.
"""
import argparse
import hashlib
import json
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "host"))
import verify  # noqa: E402  (host/verify.py: same parser the verifier uses)


class TamperError(Exception):
    pass


def _find(lines, seq):
    """Return the index of the line holding record `seq`."""
    for i, raw in enumerate(lines):
        rec, _ = verify.parse_line(raw)
        if rec is not None and rec["seq"] == seq:
            return i
    raise TamperError("no record with seq %d" % seq)


def _render(rec, rehash):
    """Rebuild a record line in the exact SPEC field order. Keeps the old hash
    unless rehash is set, in which case the hash matches the new body."""
    body = '{"seq":%d,"ts_ns":%d,"src":"%s","type":"%s","msg":%s,"prev":"%s"' % (
        rec["seq"], rec["ts_ns"], rec["src"], rec["type"],
        json.dumps(rec["msg"], ensure_ascii=False), rec["prev"])
    h = hashlib.sha256(body.encode("utf-8")).hexdigest() if rehash else rec["hash"]
    return body + ',"hash":"%s"}\n' % h


def set_kv(msg, assignments):
    """Replace key=value tokens in a msg like 'alarm_id=7 value=9.80 z=5.2'.
    A key that is not present is appended."""
    toks = msg.split(" ") if msg else []
    for a in assignments:
        if "=" not in a:
            raise TamperError("--set expects key=value, got %r" % a)
        key = a.split("=", 1)[0]
        for i, t in enumerate(toks):
            if t.split("=", 1)[0] == key and "=" in t:
                toks[i] = a
                break
        else:
            toks.append(a)
    return " ".join(toks)


def edit(lines, seq, new_msg=None, assignments=None, rehash=False):
    lines = list(lines)
    i = _find(lines, seq)
    rec, _ = verify.parse_line(lines[i])
    if new_msg is not None:
        rec["msg"] = new_msg
    if assignments:
        rec["msg"] = set_kv(rec["msg"], assignments)
    lines[i] = _render(rec, rehash)
    return lines, "edited seq %d (line %d)%s" % (seq, i + 1, ", rehashed" if rehash else "")


def delete(lines, seq, count=1):
    lines = list(lines)
    if count < 1:
        raise TamperError("--count must be at least 1")
    i = _find(lines, seq)
    for k in range(count):
        _find(lines[i:i + count], seq + k)  # all deleted records must exist and be consecutive
    del lines[i:i + count]
    return lines, "deleted seq %d..%d (from line %d)" % (seq, seq + count - 1, i + 1)


def reorder(lines, seq, other=None):
    lines = list(lines)
    other = seq + 1 if other is None else other
    if other == seq:
        raise TamperError("--with must name a different record")
    i, j = _find(lines, seq), _find(lines, other)
    lines[i], lines[j] = lines[j], lines[i]
    return lines, "swapped seq %d (line %d) with seq %d (line %d)" % (seq, i + 1, other, j + 1)


def main(argv=None):
    ap = argparse.ArgumentParser(description="Make a tampered copy of a SentinelLog audit log (demo/tests).")
    sub = ap.add_subparsers(dest="mode", required=True)

    def common(p):
        p.add_argument("log", help="input audit.log")
        out = p.add_mutually_exclusive_group(required=True)
        out.add_argument("-o", "--output", help="write the tampered copy here")
        out.add_argument("--in-place", action="store_true", help="overwrite the input file")
        p.add_argument("--seq", type=int, required=True, help="seq number of the target record")

    p = sub.add_parser("edit", help="change one record's msg")
    common(p)
    p.add_argument("--set", action="append", metavar="KEY=VALUE", help="replace a key=value token in msg (repeatable)")
    p.add_argument("--msg", help="replace the whole msg")
    p.add_argument("--rehash", action="store_true", help="also recompute the edited record's own hash")
    p = sub.add_parser("delete", help="remove records")
    common(p)
    p.add_argument("--count", type=int, default=1, help="number of consecutive records to delete (default 1)")
    p = sub.add_parser("reorder", help="swap two records")
    common(p)
    p.add_argument("--with", dest="other", type=int, help="seq of the record to swap with (default seq+1)")
    a = ap.parse_args(argv)

    if a.mode == "edit" and a.msg is None and not a.set:
        ap.error("edit needs --set KEY=VALUE or --msg TEXT")
    try:
        with open(a.log, encoding="utf-8") as f:
            lines = f.readlines()
        if a.mode == "edit":
            out, what = edit(lines, a.seq, a.msg, a.set, a.rehash)
        elif a.mode == "delete":
            out, what = delete(lines, a.seq, a.count)
        else:
            out, what = reorder(lines, a.seq, a.other)
        dest = a.log if a.in_place else a.output
        with open(dest, "w", encoding="utf-8", newline="") as f:
            f.writelines(out)
    except (OSError, TamperError) as e:
        print("tamper: %s" % e, file=sys.stderr)
        return 2
    print("tamper: %s -> %s" % (what, dest), file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
