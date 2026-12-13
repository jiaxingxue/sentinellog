#!/usr/bin/env python3
"""Generate labelled triage training data from simulated sensor scenarios (docs/SPEC.md section 7.3).

Labels are the simulator's ground truth (which fault was injected and active when the alarm fired),
never an external AI service. Each scenario runs a Python port of core/ewma.c (same arithmetic) and
captures every alarm exactly as the watchdog would: PRE samples up to the alarm sample, POST samples
after it, the frozen baseline (mu, sd) and z.

Scenario models (all deltas in units of the true noise sd):
  NOMINAL       noise only; the alarm is a false alarm on the noise
  TRANSIENT     door-open style: short bump (3-25 samples), square or decaying, then back to baseline
  DRIFT         compressor runaway: a ramp away from baseline, steady or accelerating. Note: the
                EWMA baseline follows slow ramps (its variance grows with them), so only ramps of
                roughly 1 sd per sample or more raise an alarm at z 5.0; slower drift is a
                watchdog limit, not something triage can label.
  SENSOR_FAULT  stuck / dropped-out sensor: flat line at 0, at a rail, or at a fixed offset
  EXCURSION     real sustained level change (step, optional short rise), noise continues

Outputs:
  data/scenarios.csv  one row per alarm: scenario, class, params, z_on, the 8 features
  triage/windows.csv  same alarms with the raw request (mu, sd, z, pre, post) - for the golden set
  data/triage_demo.csv  a 33 s replay for sensor_sim -r with one event of each fault class
                        (columns t,truth,value; sensor_sim reads the last field)
Usage: tools/gen_scenarios.py [--per-class 300] [--seed 2026] [--out-dir .]
"""
import argparse
import csv
import math
import os
import random
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from triage.features import CLASSES, FEATURES, POST, PRE, f32, features  # noqa: E402

ALPHA = 0.05
Z_OFF = 2.0
WARMUP = 50
MIN_STD = 1e-3
SETTLE = 300          # noise-only samples before a fault starts
GUARD = 60            # alarms within this many samples after a fault ends are ambiguous: skipped


class Ewma:
    """Port of core/ewma.c sl_ewma_update(), same operation order."""

    def __init__(self, z_on):
        self.z_on, self.mean, self.var, self.n, self.in_alarm = z_on, 0.0, 0.0, 0, False

    def update(self, x):
        if self.n == 0:
            self.mean, self.var, self.n = x, 0.0, 1
            return 0.0, None
        sd = math.sqrt(self.var)
        if sd < MIN_STD:
            sd = MIN_STD
        z = (x - self.mean) / sd
        ev = None
        if self.n >= WARMUP:
            if not self.in_alarm and abs(z) >= self.z_on:
                self.in_alarm, ev = True, "ALARM"
            elif self.in_alarm and abs(z) < Z_OFF:
                self.in_alarm, ev = False, "CLEAR"
        if not self.in_alarm:
            diff = x - self.mean
            self.mean += ALPHA * diff
            self.var = (1.0 - ALPHA) * (self.var + ALPHA * diff * diff)
        self.n += 1
        return z, ev


def make_signal(cls, rng, n_total):
    """Returns (values, clean, sigma, fault_start, fault_end, params). fault_end is exclusive."""
    base = rng.uniform(2.0, 10.0)
    sigma = rng.uniform(0.05, 0.3)
    sign = rng.choice((-1.0, 1.0))
    x = [base + sigma * rng.gauss(0.0, 1.0) for _ in range(n_total)]
    clean = list(x)
    t0 = SETTLE + rng.randrange(0, 100)
    params = _inject(cls, rng, x, t0, n_total, base, sigma, sign)
    t1 = None if cls == "NOMINAL" else (t0 + int(params.split("dur=")[1].split()[0]) if cls == "TRANSIENT" else n_total)
    return x, clean, sigma, (None if cls == "NOMINAL" else t0), t1, params


def _inject(cls, rng, x, t0, n_total, base, sigma, sign):
    if cls == "NOMINAL":
        return "base=%.2f sigma=%.3f" % (base, sigma)
    if cls == "TRANSIENT":
        dur = rng.randint(3, 25)
        amp = rng.uniform(6.0, 30.0) * sigma * sign
        decay = rng.random() < 0.5
        for k in range(dur):
            x[t0 + k] += amp * (math.exp(-3.0 * k / dur) if decay else 1.0)
        return "amp=%.1fsd dur=%d decay=%d" % (amp / sigma, dur, decay)
    if cls == "DRIFT":
        if rng.random() < 0.5:   # accelerating
            acc = rng.uniform(0.002, 0.05) * sigma * sign
            for k in range(t0, n_total):
                x[k] += acc * (k - t0) ** 2
            return "acc=%.4fsd" % (acc / sigma)
        slope = rng.uniform(0.3, 4.0) * sigma * sign   # steady ramp
        for k in range(t0, n_total):
            x[k] += slope * (k - t0)
        return "slope=%.2fsd" % (slope / sigma)
    if cls == "SENSOR_FAULT":
        mode = rng.choice(("zero", "rail", "offset"))
        level = 0.0 if mode == "zero" else base + sign * rng.uniform(8.0, 60.0) * sigma
        if mode == "rail":
            level = round(level)   # a saturated ADC reads a round value
        for k in range(t0, n_total):
            x[k] = level
        return "mode=%s level=%.2f" % (mode, level)
    if cls == "EXCURSION":
        amp = rng.uniform(5.0, 30.0) * sigma * sign
        rise = rng.randint(0, 5)
        for k in range(t0, n_total):
            x[k] += amp * min(1.0, (k - t0 + 1) / (rise + 1))
        return "amp=%.1fsd rise=%d" % (amp / sigma, rise)
    raise ValueError(cls)


def alarms(values, z_on):
    """All alarms the watchdog would forward: (alarm_index, mu, sd, z, pre, post). One collector."""
    det = Ewma(z_on)
    ring = []
    out = []
    collecting = None
    for i, v in enumerate(values):
        mu, var = det.mean, det.var
        z, ev = det.update(v)
        ring.append(f32(v))
        if len(ring) > PRE:
            ring.pop(0)
        if collecting is not None:
            collecting[5].append(f32(v))
            if len(collecting[5]) == POST:
                out.append(collecting)
                collecting = None
        elif ev == "ALARM" and len(ring) == PRE:
            sd = math.sqrt(var)
            if sd < MIN_STD:
                sd = MIN_STD
            collecting = (i, mu, sd, z, list(ring), [])
    return out


DEMO_EVENTS = [   # (start sample, truth, kind) at 100 Hz; base 4.0, noise sd 0.1 (sensor_sim defaults)
    (800, "TRANSIENT", "door"),
    (1400, "EXCURSION", "step"),
    (2200, "SENSOR_FAULT", "stuck"),
    (2900, "DRIFT", "drift"),
]
DEMO_LEN = 3300


def write_demo(path, seed):
    """One event of each fault class, each long enough for its alarm plus the 0.32 s triage window,
    then back to baseline so the alarm clears before the next event."""
    rng = random.Random(seed)
    base, sigma = 4.0, 0.1
    x = [base + sigma * rng.gauss(0.0, 1.0) for _ in range(DEMO_LEN)]
    truth = ["-"] * DEMO_LEN
    for t0, label, kind in DEMO_EVENTS:
        if kind == "door":            # 120 ms bump of +1.5 decaying to baseline
            for k in range(12):
                x[t0 + k] += 1.5 * math.exp(-3.0 * k / 12)
            span = 12
        elif kind == "step":          # +1.2 (12 sd) for 3 s
            span = 300
            for k in range(span):
                x[t0 + k] += 1.2
        elif kind == "stuck":         # sensor reads a constant 0.00 for 2 s
            span = 200
            for k in range(span):
                x[t0 + k] = 0.0
        else:                         # compressor runaway: ramp of 2.5 sd per sample to the end
            span = DEMO_LEN - t0
            for k in range(span):
                x[t0 + k] += 2.5 * sigma * k
        for k in range(span):
            truth[t0 + k] = label
    with open(path, "w") as fh:
        fh.write("t,truth,value\n")
        for i in range(DEMO_LEN):
            fh.write("%d,%s,%.3f\n" % (i + 1, truth[i], x[i]))


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--per-class", type=int, default=300)
    ap.add_argument("--seed", type=int, default=2026)
    ap.add_argument("--out-dir", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
    a = ap.parse_args()
    rng = random.Random(a.seed)
    rows = {c: [] for c in CLASSES}
    sid = 0
    while any(len(rows[c]) < a.per_class for c in CLASSES):
        for cls in CLASSES:
            if len(rows[cls]) >= a.per_class:
                continue
            sid += 1
            z_on = rng.choice((4.0, 4.5, 5.0)) if cls != "NOMINAL" else rng.choice((3.5, 4.0, 4.5))
            n = SETTLE + 100 + 250 if cls != "NOMINAL" else 4000
            x, clean, sigma, t0, t1, params = make_signal(cls, rng, n)
            for (i, mu, sd, z, pre, post) in alarms(x, z_on):
                if t0 is None or i < t0:
                    label = "NOMINAL"
                elif i < t1:
                    # Ground truth = the injected fault caused the alarm: it moved the alarm sample by
                    # at least 2 noise sd. Smaller (noise-driven alarms early in a fault) are ambiguous.
                    if abs(x[i] - clean[i]) < 2.0 * sigma:
                        continue
                    label = cls
                else:
                    if i < t1 + GUARD:
                        continue
                    label = "NOMINAL"
                if len(rows[label]) < a.per_class:
                    rows[label].append((sid, label, params if label == cls else "noise", z_on, i - (t0 or 0),
                                        mu, sd, z, pre, post))
                if t0 is not None:
                    break   # one fault alarm per scenario keeps the classes independent
    data_dir = os.path.join(a.out_dir, "data")
    with open(os.path.join(data_dir, "scenarios.csv"), "w", newline="") as fh:
        w = csv.writer(fh, lineterminator="\n")
        w.writerow(["scenario", "label", "params", "z_on", "alarm_after_onset"] + FEATURES)
        for c in CLASSES:
            for r in rows[c]:
                f = features(r[5], r[6], r[7], r[8], r[9])
                w.writerow(list(r[:5]) + ["%.17g" % v for v in f])
    with open(os.path.join(a.out_dir, "triage", "windows.csv"), "w", newline="") as fh:
        w = csv.writer(fh, lineterminator="\n")
        w.writerow(["scenario", "label", "mu", "sd", "z"] + ["pre%d" % i for i in range(PRE)] +
                   ["post%d" % i for i in range(POST)])
        for c in CLASSES:
            for r in rows[c]:
                w.writerow([r[0], r[1], "%.17g" % r[5], "%.17g" % r[6], "%.17g" % r[7]] +
                           ["%.9g" % v for v in r[8] + r[9]])
    write_demo(os.path.join(data_dir, "triage_demo.csv"), a.seed)
    print("scenarios: %d simulated, rows per class: %s" % (sid, {c: len(rows[c]) for c in CLASSES}))


if __name__ == "__main__":
    main()
