/* SentinelLog core unit tests. Build: make test  (Linux, gcc). Also builds with qcc. */
#include "../sha256.h"
#include "../hashchain.h"
#include "../ewma.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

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

int main(void) {
    test_sha256();
    test_chain();
    test_parse();
    test_ewma();
    printf("%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
