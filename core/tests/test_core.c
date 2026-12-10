/* SentinelLog core unit tests. Build: make test  (Linux, gcc). Also builds with qcc. */
#include "../sha256.h"
#include "../hashchain.h"
#include "../ewma.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <unistd.h>

static int fails = 0, passes = 0;
#define CHECK(cond, name) do { if (cond) passes++; else { fails++; printf("FAIL: %s (line %d)\n", name, __LINE__); } } while (0)

static void test_sha256(void) {
    char h[65];
    /* NIST FIPS 180-4 test vectors */
    sl_sha256_hex("", 0, h);
    CHECK(strcmp(h, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 0, "sha256 empty");
    sl_sha256_hex("abc", 3, h);
    CHECK(strcmp(h, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0, "sha256 abc");
    {
        const char *m = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
        sl_sha256_hex(m, strlen(m), h);
        CHECK(strcmp(h, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1") == 0, "sha256 448-bit");
    }
    {
        static char mil[1000000];
        memset(mil, 'a', sizeof mil);
        sl_sha256_hex(mil, sizeof mil, h);
        CHECK(strcmp(h, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0") == 0, "sha256 million a");
    }
}

static void test_chain(void) {
    sl_chain ch, vch;
    char lines[3][SL_MAX_LINE], h[65], prev[65];
    int i, r;
    sl_chain_init(&ch);
    CHECK(sl_chain_append(&ch, 1000, "auditlogd", "BOOT", "auditlogd start pid=1", lines[0]) > 0, "append 1");
    CHECK(sl_chain_append(&ch, 2000, "watchdog", "ALARM", "alarm_id=1 value=9.8 z=5.2 \"q\" \\ x", lines[1]) > 0, "append 2 escaping");
    CHECK(sl_chain_append(&ch, 3000, "watchdog", "ALARM_CLEAR", "alarm_id=1", lines[2]) > 0, "append 3");
    CHECK(ch.seq == 3, "seq advanced");

    /* verify whole chain */
    sl_chain_init(&vch);
    memcpy(prev, vch.head, 65);
    for (i = 0; i < 3; i++) {
        r = sl_verify_line(lines[i], prev, (uint64_t)i + 1, h);
        CHECK(r == 0, "verify ok");
        memcpy(prev, h, 65);
    }
    CHECK(strcmp(prev, ch.head) == 0, "head matches");

    /* tamper: change one character of msg in line 2 -> hash mismatch */
    {
        char t[SL_MAX_LINE];
        char *p;
        strcpy(t, lines[1]);
        p = strstr(t, "9.8");
        p[0] = '1';
        sl_chain_init(&vch);
        r = sl_verify_line(lines[0], vch.head, 1, h);
        CHECK(r == 0, "line1 ok before tamper");
        r = sl_verify_line(t, h, 2, h);
        CHECK(r == 2, "tamper detected as hash mismatch");
    }
    /* deletion: skip line 2 -> line 3 prev mismatch */
    sl_chain_init(&vch);
    sl_verify_line(lines[0], vch.head, 1, h);
    r = sl_verify_line(lines[2], h, 2, h);
    CHECK(r == 3, "deletion detected as prev mismatch");

    /* invalid input */
    {
        char out[SL_MAX_LINE];
        CHECK(sl_chain_append(&ch, 1, "bad|src", "T", "m", out) == -1, "reject bad tag");
        CHECK(sl_chain_append(&ch, 1, "", "T", "m", out) == -1, "reject empty tag");
    }
}

static void test_parse(void) {
    char b1[] = "watchdog|ALARM|alarm_id=3 z=4.5\n";
    char b2[] = "no-pipes-here";
    char b3[] = "a|b|c|with|pipes";
    char *s, *t, *m;
    CHECK(sl_parse_event(b1, strlen(b1), &s, &t, &m) == 0 && strcmp(s, "watchdog") == 0 &&
          strcmp(t, "ALARM") == 0 && strcmp(m, "alarm_id=3 z=4.5") == 0, "parse ok");
    CHECK(sl_parse_event(b2, strlen(b2), &s, &t, &m) == -1, "parse reject");
    CHECK(sl_parse_event(b3, strlen(b3), &s, &t, &m) == 0 && strcmp(m, "c|with|pipes") == 0, "msg may contain pipes");
}

/* ---- sl_chain_resume ---------------------------------------------------- */

static void make_tmp(char *path) {      /* path: char[32] */
    int fd;
    strcpy(path, "/tmp/sl_resume_XXXXXX");
    fd = mkstemp(path);
    if (fd >= 0) close(fd);
}

static void write_file(const char *path, const char *data) {
    FILE *f = fopen(path, "wb");
    if (f) { fputs(data, f); fclose(f); }
}

/* Append n records to the file through the chain; returns 0 on success. */
static int append_records(const char *path, sl_chain *ch, int n, uint64_t ts0, const char *tag) {
    char out[SL_MAX_LINE], msg[64];
    FILE *f = fopen(path, "ab");
    int i;
    if (!f) return -1;
    for (i = 0; i < n; i++) {
        snprintf(msg, sizeof msg, "%s n=%d", tag, i);
        if (sl_chain_append(ch, ts0 + (uint64_t)i * 1000, "watchdog", "SAMPLE_SUMMARY", msg, out) < 0) {
            fclose(f); return -1;
        }
        fprintf(f, "%s\n", out);
    }
    fclose(f);
    return 0;
}

/* Verify a whole file with the C verifier: returns record count, or -line on failure. */
static long verify_file(const char *path) {
    sl_chain c;
    sl_resume_info info;
    int r = sl_chain_resume(&c, path, &info);
    return r == SL_RESUME_OK ? (long)info.records : -(long)info.bad_line;
}

static long file_size(const char *path) {
    FILE *f = fopen(path, "rb");
    long n;
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fclose(f);
    return n;
}

static void test_resume(void) {
    char path[32];
    sl_chain ch, rch;
    sl_resume_info info;
    int r;

    /* missing file -> fresh genesis chain */
    r = sl_chain_resume(&rch, "/tmp/sl_resume_does_not_exist_9f3a", &info);
    CHECK(r == SL_RESUME_OK && rch.seq == 0 && info.records == 0, "resume: missing file = genesis");
    CHECK(strspn(rch.head, "0") == 64, "resume: genesis head is zeros");

    /* empty file -> genesis; NULL info allowed */
    make_tmp(path);
    r = sl_chain_resume(&rch, path, NULL);
    CHECK(r == SL_RESUME_OK && rch.seq == 0, "resume: empty file = genesis");

    /* write 5, "restart", resume, write 5 more -> whole file verifies, 10 records */
    sl_chain_init(&ch);
    CHECK(append_records(path, &ch, 5, 1000000, "run1") == 0, "resume: first run written");
    r = sl_chain_resume(&rch, path, &info);
    CHECK(r == SL_RESUME_OK && info.records == 5, "resume: 5 records verified");
    CHECK(rch.seq == ch.seq && strcmp(rch.head, ch.head) == 0, "resume: seq and head match writer");
    CHECK(rch.last_ts_ns == ch.last_ts_ns && rch.last_ts_ns == 1004000, "resume: last ts restored");
    CHECK(info.good_bytes == file_size(path) && info.needs_newline == 0, "resume: good_bytes = file size");
    CHECK(append_records(path, &rch, 5, 2000000, "run2") == 0, "resume: second run written");
    CHECK(verify_file(path) == 10, "resume: resumed chain verifies INTACT (C)");

    /* cross-check with the host verifier when it is available (Linux dev tree;
     * skipped on the QNX target, which has no Python or host/ folder) */
    if (access("host/verify.py", R_OK) == 0 && system("python3 -c '' >/dev/null 2>&1") == 0) {
        char cmd[128];
        snprintf(cmd, sizeof cmd, "python3 host/verify.py %s >/dev/null", path);
        CHECK(system(cmd) == 0, "resume: resumed chain verifies INTACT (host/verify.py)");
    } else {
        printf("SKIP: host/verify.py cross-check (not available here)\n");
    }

    /* torn tail: crash mid-write leaves a partial, unterminated last line */
    {
        long good = file_size(path);
        FILE *f = fopen(path, "ab");
        if (f) { fputs("{\"seq\":11,\"ts_ns\":3000000,\"src\":\"watch", f); fclose(f); }
        r = sl_chain_resume(&rch, path, &info);
        CHECK(r == SL_RESUME_TORN && info.bad_line == 11, "resume: torn tail detected");
        CHECK(rch.seq == 10 && info.good_bytes == good, "resume: torn tail keeps last good state");
        /* the documented recovery: truncate to good_bytes and continue */
        CHECK(truncate(path, info.good_bytes) == 0, "resume: truncate torn tail");
        CHECK(append_records(path, &rch, 2, 3000000, "run3") == 0, "resume: append after truncate");
        CHECK(verify_file(path) == 12, "resume: chain intact after torn-tail recovery");
    }

    /* complete last record without '\n' -> OK, caller must write '\n' first */
    {
        char p2[32], out[SL_MAX_LINE];
        FILE *f;
        make_tmp(p2);
        sl_chain_init(&ch);
        f = fopen(p2, "wb");
        sl_chain_append(&ch, 10, "auditlogd", "BOOT", "start", out);
        if (f) { fputs(out, f); fclose(f); }
        r = sl_chain_resume(&rch, p2, &info);
        CHECK(r == SL_RESUME_OK && rch.seq == 1 && info.needs_newline == 1, "resume: unterminated valid record accepted");
        remove(p2);
    }

    /* tampered middle record -> hash mismatch reported at its line; chain stops before it */
    {
        char p3[32], buf[8 * SL_MAX_LINE], *q;
        FILE *f;
        size_t n;
        make_tmp(p3);
        sl_chain_init(&ch);
        append_records(p3, &ch, 4, 100, "t");
        f = fopen(p3, "rb");
        n = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
        if (f) fclose(f);
        buf[n] = '\0';
        q = strstr(buf, "t n=2");
        if (q) q[4] = '7';
        write_file(p3, buf);
        r = sl_chain_resume(&rch, p3, &info);
        CHECK(r == 2 && info.bad_line == 3 && rch.seq == 2, "resume: tamper -> hash mismatch at line 3");
        remove(p3);
    }

    /* ts_ns going backwards (e.g. RTC reset) is reported */
    {
        char p4[32];
        make_tmp(p4);
        sl_chain_init(&ch);
        append_records(p4, &ch, 2, 5000, "a");
        append_records(p4, &ch, 1, 10, "b");     /* earlier timestamp */
        r = sl_chain_resume(&rch, p4, &info);
        CHECK(r == SL_RESUME_TS_BACK && info.bad_line == 3 && rch.seq == 2, "resume: ts reversal detected");
        remove(p4);
    }

    /* blank lines are skipped like host/verify.py does */
    {
        char p5[32];
        make_tmp(p5);
        sl_chain_init(&ch);
        append_records(p5, &ch, 1, 1, "x");
        { FILE *f = fopen(p5, "ab"); if (f) { fputs("\n", f); fclose(f); } }
        append_records(p5, &ch, 1, 2, "y");
        CHECK(verify_file(p5) == 2, "resume: blank line skipped");
        remove(p5);
    }
    remove(path);
}

static void test_ewma(void) {
    sl_ewma d;
    int i, alarms = 0, clears = 0, first_alarm = -1;
    double z;
    sl_ewma_init(&d, 0.05, 4.0, 2.0, 50);
    /* deterministic pseudo-noise around 4.0 C, then an excursion to 9.0 at i=300..340 */
    for (i = 0; i < 500; i++) {
        double noise = 0.1 * sin(i * 0.7) + 0.05 * sin(i * 2.3);
        double x = 4.0 + noise + ((i >= 300 && i < 340) ? 5.0 : 0.0);
        sl_ewma_event ev = sl_ewma_update(&d, x, &z);
        if (ev == SL_EV_ALARM) { alarms++; if (first_alarm < 0) first_alarm = i; }
        if (ev == SL_EV_CLEAR) clears++;
    }
    CHECK(alarms == 1, "exactly one alarm");
    CHECK(first_alarm == 300, "alarm on first excursion sample");
    CHECK(clears == 1, "alarm clears after excursion");
}

/* Feed n copies of x; return the number of SL_EV_ALARM events seen. */
static int feed_const(sl_ewma *d, double x, int n) {
    int i, alarms = 0;
    for (i = 0; i < n; i++)
        if (sl_ewma_update(d, x, NULL) == SL_EV_ALARM) alarms++;
    return alarms;
}

static void test_ewma_edge(void) {
    sl_ewma d;
    double z;
    sl_ewma_event ev;
    int i, bad = 0;

    /* --- NaN / Inf input: rejected, state untouched, detector still works --- */
    sl_ewma_init(&d, 0.05, 4.0, 2.0, 10);
    z = 0.0;
    ev = sl_ewma_update(&d, NAN, &z);           /* NaN as the very first sample */
    CHECK(ev == SL_EV_NONE && isnan(z), "nan first sample: no event, z=NaN");
    CHECK(d.n == 0 && d.n_invalid == 1, "nan first sample: not counted as accepted");
    feed_const(&d, 4.0, 50);
    {
        double mean0 = d.mean, var0 = d.var;
        uint32_t n0 = d.n;
        ev = sl_ewma_update(&d, NAN, &z);
        CHECK(ev == SL_EV_NONE && isnan(z), "nan: no event, z=NaN");
        ev = sl_ewma_update(&d, INFINITY, &z);
        CHECK(ev == SL_EV_NONE && isnan(z), "+inf: no event");
        ev = sl_ewma_update(&d, -INFINITY, NULL);   /* NULL z_out allowed */
        CHECK(ev == SL_EV_NONE, "-inf: no event");
        CHECK(d.mean == mean0 && d.var == var0 && d.n == n0, "non-finite leaves state unchanged");
        CHECK(d.n_invalid == 4, "n_invalid counts rejected samples");
        CHECK(!isnan(d.mean) && !isnan(d.var), "baseline not poisoned");
    }
    ev = sl_ewma_update(&d, 9.0, &z);           /* real excursion still detected */
    CHECK(ev == SL_EV_ALARM && z > 4.0, "alarm still fires after NaN input");
    /* NaN while in alarm must not clear it */
    ev = sl_ewma_update(&d, NAN, NULL);
    CHECK(ev == SL_EV_NONE && d.in_alarm == 1, "nan does not clear an active alarm");
    ev = sl_ewma_update(&d, 4.0, NULL);
    CHECK(ev == SL_EV_CLEAR, "alarm clears on return to baseline");

    /* --- Constant signal: z == 0 exactly, never alarms, var stays 0 --- */
    sl_ewma_init(&d, 0.05, 4.0, 2.0, 50);
    for (i = 0; i < 1000; i++) {
        ev = sl_ewma_update(&d, 4.0, &z);
        if (ev != SL_EV_NONE || z != 0.0) bad++;
    }
    CHECK(bad == 0, "constant signal: no events, z == 0");
    CHECK(d.var == 0.0 && d.mean == 4.0, "constant signal: mean exact, var 0");
    /* small step below z_on * min_std (4e-3) does not alarm; a larger one does */
    ev = sl_ewma_update(&d, 4.0 + 0.002, &z);
    CHECK(ev == SL_EV_NONE && z > 1.9 && z < 2.1, "constant then tiny step: z uses min_std floor");
    sl_ewma_init(&d, 0.05, 4.0, 2.0, 50);
    feed_const(&d, 4.0, 100);
    ev = sl_ewma_update(&d, 4.5, &z);
    CHECK(ev == SL_EV_ALARM && isfinite(z), "constant then step: alarm, finite z");
    /* constant zero signal (no divide-by-zero) */
    sl_ewma_init(&d, 0.05, 4.0, 2.0, 5);
    CHECK(feed_const(&d, 0.0, 200) == 0, "all-zero signal: no alarm");

    /* --- Warmup boundary --- */
    /* spike at accepted-sample index warmup-1: suppressed */
    sl_ewma_init(&d, 0.05, 4.0, 2.0, 50);
    feed_const(&d, 4.0, 49);
    ev = sl_ewma_update(&d, 100.0, &z);
    CHECK(ev == SL_EV_NONE && z > 4.0, "warmup: spike at index warmup-1 suppressed");
    CHECK(d.in_alarm == 0, "warmup: not in alarm after suppressed spike");
    /* spike at index warmup: alarms */
    sl_ewma_init(&d, 0.05, 4.0, 2.0, 50);
    feed_const(&d, 4.0, 50);
    ev = sl_ewma_update(&d, 100.0, &z);
    CHECK(ev == SL_EV_ALARM, "warmup: spike at index warmup alarms");
    /* NaN samples do not count toward warmup */
    sl_ewma_init(&d, 0.05, 4.0, 2.0, 50);
    feed_const(&d, 4.0, 49);
    for (i = 0; i < 10; i++) sl_ewma_update(&d, NAN, NULL);
    ev = sl_ewma_update(&d, 100.0, NULL);
    CHECK(ev == SL_EV_NONE, "warmup: NaN samples do not shorten warmup");
    /* warmup 0 and 1: first sample only seeds the mean, second can alarm */
    sl_ewma_init(&d, 0.05, 4.0, 2.0, 0);
    CHECK(sl_ewma_update(&d, 100.0, NULL) == SL_EV_NONE, "warmup 0: first sample seeds, no alarm");
    CHECK(sl_ewma_update(&d, 0.0, NULL) == SL_EV_ALARM, "warmup 0: second sample can alarm");
    sl_ewma_init(&d, 0.05, 4.0, 2.0, 1);
    sl_ewma_update(&d, 4.0, NULL);
    CHECK(sl_ewma_update(&d, 9.0, NULL) == SL_EV_ALARM, "warmup 1: second sample can alarm");

    /* --- Negative excursion and hysteresis --- */
    sl_ewma_init(&d, 0.05, 4.0, 2.0, 10);
    for (i = 0; i < 200; i++) sl_ewma_update(&d, 4.0 + 0.1 * sin(i * 0.7), NULL);
    CHECK(sl_ewma_update(&d, -5.0, &z) == SL_EV_ALARM && z < -4.0, "negative excursion alarms");
    /* sustained shift: baseline frozen, alarm stays on */
    CHECK(feed_const(&d, -5.0, 500) == 0 && d.in_alarm == 1, "sustained shift keeps alarm on");
    CHECK(sl_ewma_update(&d, 4.0, NULL) == SL_EV_CLEAR, "clears on return to frozen baseline");
}

int main(void) {
    test_sha256();
    test_chain();
    test_parse();
    test_resume();
    test_ewma();
    test_ewma_edge();
    printf("%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
