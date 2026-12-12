"""SentinelLog triage features - line-by-line Python port of sl_triage_features() in triage_feat.c.

Same operations in the same order on IEEE doubles, so the C and Python features are bit-identical
(checked by triage/tests/test_triage.c against triage/golden.csv). Windows are float32, as in the
watchdog's sl_triage_req. Keep this file and triage_feat.c in step.
"""
import math
import struct

PRE = 32
POST = 32
CLASSES = ["NOMINAL", "TRANSIENT", "DRIFT", "SENSOR_FAULT", "EXCURSION"]
FEATURES = ["z_abs", "pre_level", "pre_slope", "post_level", "post_tail", "post_slope", "post_sd", "post_elev"]


def f32(x):
    """Round a double to float32 and back, as the watchdog does when it fills the request."""
    try:
        return struct.unpack("f", struct.pack("f", x))[0]
    except OverflowError:
        return math.copysign(math.inf, x)


def _odev(x, mu, sd, s):
    if not math.isfinite(x):
        return 0.0
    return s * (x - mu) / sd


def _mean_dev(xs, a, b, mu, sd, s):
    total = 0.0
    for i in range(a, b):
        total += _odev(xs[i], mu, sd, s)
    return total / float(b - a)


def features(mu, sd, z, pre, post):
    """pre: PRE float32 values ending with the alarm sample; post: POST float32 values after it."""
    if not sd > 0.0:
        sd = 1e-3
    s = -1.0 if z < 0.0 else 1.0
    pre_early = _mean_dev(pre, 0, 16, mu, sd, s)
    pre_late = _mean_dev(pre, 16, PRE - 1, mu, sd, s)
    post_mean = _mean_dev(post, 0, POST, mu, sd, s)
    ss = 0.0
    elev = 0
    for i in range(POST):
        d = _odev(post[i], mu, sd, s)
        ss += (d - post_mean) * (d - post_mean)
        if d > 3.0:
            elev += 1
    f = [
        abs(z),
        pre_late,
        pre_late - pre_early,
        post_mean,
        _mean_dev(post, 24, POST, mu, sd, s),
        _mean_dev(post, 16, POST, mu, sd, s) - _mean_dev(post, 0, 16, mu, sd, s),
        math.sqrt(ss / float(POST)),
        float(elev) / float(POST),
    ]
    if not math.isfinite(f[0]):
        f[0] = 0.0
    return f
