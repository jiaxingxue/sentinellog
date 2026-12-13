/* Golden test for the advisory triage (docs/SPEC.md section 7.3): every row of triage/golden.csv
 * must give bit-identical features to triage/features.py and the same class and confidence as the
 * Python model. Runs on Linux (make test with TRIAGE=1) and on QNX (scripts/build-qnx.sh TRIAGE=1).
 * Usage: test_triage [triage/golden.csv] */
#include "../triage_feat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails = 0, checks = 0;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static int class_index(const char *name) {
    int i;
    for (i = 0; i <= SL_TC_UNCLASSIFIED; i++)
        if (strcmp(name, sl_triage_class_name(i)) == 0) return i;
    return -1;
}

static void test_format(void) {
    char b[256];
    sl_triage_format(b, sizeof b, 7, SL_TC_EXCURSION, 0.93, 41);
    CHECK(strcmp(b, "triage|TRIAGE|alarm_id=7 class=EXCURSION conf=0.93 model=" SL_TRIAGE_MODEL_SHA12
                    " triage_us=41\n") == 0, "format: %s", b);
    sl_triage_format(b, sizeof b, 8, SL_TC_TRANSIENT, 0.59, 12);
    CHECK(strstr(b, "class=TRANSIENT conf=0.59 ") && strstr(b, " triage_us=12 review=human\n"), "review: %s", b);
    sl_triage_format(b, sizeof b, 9, SL_TC_DRIFT, 1.0, SL_TRIAGE_BUDGET_US + 1);
    CHECK(strstr(b, "class=UNCLASSIFIED conf=0.00 ") && strstr(b, "review=human\n"), "budget: %s", b);
    sl_triage_format(b, sizeof b, 9, SL_TC_DRIFT, 1.0, SL_TRIAGE_BUDGET_US);
    CHECK(strstr(b, "class=DRIFT conf=1.00 ") && !strstr(b, "review"), "at budget: %s", b);
    CHECK(strlen(b) < 512, "record fits a 512-byte audit write");
    CHECK(sizeof(sl_triage_req) <= 512, "request fits PLAT_CHAN_MAX");
}

static void test_nonfinite(void) {
    sl_triage_req r;
    double f[SL_TRIAGE_NFEAT], conf;
    int i, c;
    memset(&r, 0, sizeof r);
    r.mu = 4.0; r.sd = 0.1; r.z = -1.0 / 0.0;
    for (i = 0; i < SL_TRIAGE_PRE; i++) r.pre[i] = 0.0f / 0.0f;
    for (i = 0; i < SL_TRIAGE_POST; i++) r.post[i] = 4.0f;
    sl_triage_features(&r, f);
    for (i = 0; i < SL_TRIAGE_NFEAT; i++) CHECK(f[i] == f[i] && f[i] < 1e300 && f[i] > -1e300, "feature %d finite", i);
    c = sl_triage_classify(f, &conf);
    CHECK(c >= 0 && c < SL_TC_NMODEL && conf >= 0.0 && conf <= 1.0, "non-finite input still classifies");
}

static int test_golden(const char *path) {
    static char line[8192];
    FILE *fp = fopen(path, "r");
    int rows = 0;
    if (!fp) { printf("FAIL: cannot open %s\n", path); return -1; }
    if (!fgets(line, sizeof line, fp)) { fclose(fp); return -1; }   /* header */
    while (fgets(line, sizeof line, fp)) {
        sl_triage_req r;
        double f[SL_TRIAGE_NFEAT], conf, want_conf;
        char *tok, *save = NULL, want[32];
        int i, c, want_c, same = 1;
        memset(&r, 0, sizeof r);
        tok = strtok_r(line, ",\n", &save); snprintf(want, sizeof want, "%s", tok ? tok : "");
        tok = strtok_r(NULL, ",\n", &save); want_conf = tok ? strtod(tok, NULL) : -1;
        tok = strtok_r(NULL, ",\n", &save); r.mu = tok ? strtod(tok, NULL) : 0;
        tok = strtok_r(NULL, ",\n", &save); r.sd = tok ? strtod(tok, NULL) : 0;
        tok = strtok_r(NULL, ",\n", &save); r.z = tok ? strtod(tok, NULL) : 0;
        for (i = 0; i < SL_TRIAGE_PRE; i++) { tok = strtok_r(NULL, ",\n", &save); r.pre[i] = tok ? strtof(tok, NULL) : 0; }
        for (i = 0; i < SL_TRIAGE_POST; i++) { tok = strtok_r(NULL, ",\n", &save); r.post[i] = tok ? strtof(tok, NULL) : 0; }
        sl_triage_features(&r, f);
        for (i = 0; i < SL_TRIAGE_NFEAT; i++) {
            tok = strtok_r(NULL, ",\n", &save);
            if (!tok || strtod(tok, NULL) != f[i]) same = 0;
        }
        rows++;
        CHECK(same, "golden row %d: C features differ from triage/features.py", rows);
        c = sl_triage_classify(f, &conf);
        want_c = class_index(want);
        CHECK(c == want_c, "golden row %d: class %s, expected %s", rows, sl_triage_class_name(c), want);
        CHECK(conf > want_conf - 0.006 && conf < want_conf + 0.006, "golden row %d: conf %.2f, expected %.2f",
              rows, conf, want_conf);
    }
    fclose(fp);
    return rows;
}

int main(int argc, char **argv) {
    int rows;
    test_format();
    test_nonfinite();
    rows = test_golden(argc > 1 ? argv[1] : "triage/golden.csv");
    CHECK(rows >= 50, "golden set has %d rows (want >= 50)", rows);
    printf("test_triage: %d/%d checks passed, %d golden vectors, model=%s\n", checks - fails, checks,
           rows, SL_TRIAGE_MODEL_SHA12);
    return fails ? 1 : 0;
}
