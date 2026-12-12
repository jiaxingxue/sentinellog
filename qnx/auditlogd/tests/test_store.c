/* Linux tests for auditlogd's restart/resume policy (qnx/auditlogd/al_store.c). */
#define _POSIX_C_SOURCE 200809L
#include "../al_store.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int pass = 0, fail = 0;
#define CHECK(c, what) do { if (c) pass++; else { fail++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, what); } } while (0)

static char dir[256], logp[300];

static void write_file(const char *s) { FILE *f = fopen(logp, "wb"); fputs(s, f); fclose(f); }
static long file_size(void) { FILE *f = fopen(logp, "rb"); long n; fseek(f, 0, SEEK_END); n = ftell(f); fclose(f); return n; }

/* whole file verifies and holds `seq` records */
static int intact(uint64_t seq) {
    sl_chain c; sl_resume_info i;
    return sl_chain_resume(&c, logp, &i) == SL_RESUME_OK && c.seq == seq && !i.needs_newline;
}

static int count_bad_files(void) {
    DIR *d = opendir(dir); struct dirent *e; int n = 0;
    while ((e = readdir(d))) if (strstr(e->d_name, ".bad-")) n++;
    closedir(d); return n;
}

static void three_records(void) {
    al_store st;
    unlink(logp);
    al_store_open(&st, logp, 1);
    al_store_append(&st, 100, "auditlogd", "BOOT", st.boot_msg);
    al_store_append(&st, 200, "watchdog", "ALARM", "alarm_id=1");
    al_store_append(&st, 300, "watchdog", "ALARM_CLEAR", "alarm_id=1");
    al_store_close(&st);
}

/* write() that stores only half of the buffer, like a disk that fills mid-record */
static ssize_t short_write(int fd, const void *buf, size_t len) { return write(fd, buf, len / 2); }

int main(void) {
    al_store st;
    char *buf; long n; FILE *f;

    snprintf(dir, sizeof dir, "/tmp/sl-store-XXXXXX");
    if (!mkdtemp(dir)) { perror("mkdtemp"); return 1; }
    snprintf(logp, sizeof logp, "%s/audit.log", dir);

    /* 1. fresh file */
    CHECK(al_store_open(&st, logp, 11) == 0, "fresh open");
    CHECK(st.chain.seq == 0 && strcmp(st.boot_msg, "auditlogd start pid=11 new_chain") == 0, "fresh boot msg");
    al_store_close(&st);

    /* 2. restart after a clean stop: chain continues */
    three_records();
    CHECK(al_store_open(&st, logp, 12) == 0, "resume open");
    CHECK(st.chain.seq == 3, "resume seq");
    CHECK(strcmp(st.boot_msg, "auditlogd start pid=12 resumed seq=3") == 0, "resume boot msg");
    CHECK(al_store_append(&st, 400, "auditlogd", "BOOT", st.boot_msg) == 0, "append after resume");
    al_store_close(&st);
    CHECK(intact(4), "resumed file verifies");

    /* 3. ts_ns never goes backwards across a restart (clock stepped back) */
    CHECK(al_store_open(&st, logp, 13) == 0, "reopen");
    CHECK(al_store_append(&st, 50, "watchdog", "ALARM", "alarm_id=2") == 0, "append with older ts");
    al_store_close(&st);
    CHECK(intact(5), "clamped ts verifies");

    /* 4. crash mid-write: torn last line is truncated, chain continues */
    three_records();
    n = file_size();
    f = fopen(logp, "ab"); fputs("{\"seq\":4,\"ts_ns\":40", f); fclose(f);
    CHECK(al_store_open(&st, logp, 14) == 0, "torn open");
    CHECK(st.resume_rc == SL_RESUME_TORN && st.chain.seq == 3, "torn detected");
    CHECK(strstr(st.boot_msg, "resumed seq=3 repaired=torn_tail") != NULL, "torn boot msg");
    CHECK(file_size() == n, "torn tail truncated");
    al_store_append(&st, 400, "auditlogd", "BOOT", st.boot_msg);
    al_store_close(&st);
    CHECK(intact(4), "repaired file verifies");

    /* 5. last record intact but missing its newline: newline added, chain continues */
    three_records();
    n = file_size();
    if (truncate(logp, n - 1) != 0) perror("truncate");
    CHECK(al_store_open(&st, logp, 15) == 0 && st.chain.seq == 3, "no-newline resume");
    al_store_append(&st, 400, "auditlogd", "BOOT", st.boot_msg);
    al_store_close(&st);
    CHECK(intact(4), "no-newline file verifies");

    /* 6. tampered log: never appended to; kept as .bad-* and a new chain starts */
    three_records();
    f = fopen(logp, "rb"); n = file_size(); buf = calloc(1, (size_t)n + 1);
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) perror("fread");
    fclose(f);
    { char *p = strstr(buf, "alarm_id=1"); p[9] = '7'; }
    write_file(buf);
    CHECK(al_store_open(&st, logp, 16) == 0, "tampered open");
    CHECK(st.chain.seq == 0, "tampered: new chain");
    CHECK(strstr(st.boot_msg, "new_chain reason=hash_mismatch line=2 old=audit.log.bad-") != NULL, "tampered boot msg");
    CHECK(count_bad_files() == 1, "tampered file kept");
    al_store_append(&st, 500, "auditlogd", "BOOT", st.boot_msg);
    al_store_close(&st);
    CHECK(intact(1), "new chain verifies");
    free(buf);

    /* 7. short write: partial bytes removed, chain rolled back, next append continues cleanly */
    three_records();
    n = file_size();
    CHECK(al_store_open(&st, logp, 17) == 0 && st.chain.seq == 3, "open before short write");
    al_store_write_fn = short_write;
    CHECK(al_store_append(&st, 400, "watchdog", "ALARM", "alarm_id=9") == EIO, "short write reports EIO");
    al_store_write_fn = write;
    CHECK(file_size() == n && st.chain.seq == 3, "short write undone");
    CHECK(al_store_append(&st, 410, "watchdog", "ALARM", "alarm_id=9") == 0, "append after short write");
    al_store_close(&st);
    CHECK(intact(4), "file verifies after short write");
    CHECK(al_store_open(&st, logp, 18) == 0 && st.chain.seq == 4 && st.resume_rc == SL_RESUME_OK, "restart resumes, not renamed");
    al_store_close(&st);

    printf("test_store: %d passed, %d failed\n", pass, fail);
    if (!fail) { char cmd[400]; snprintf(cmd, sizeof cmd, "rm -rf %s", dir); if (system(cmd) != 0) return 1; }
    return fail ? 1 : 0;
}
