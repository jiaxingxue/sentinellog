/* auditlogd log-file store - see al_store.h. Portable POSIX + core/. */
#define _POSIX_C_SOURCE 200809L
#include "al_store.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

ssize_t (*al_store_write_fn)(int, const void *, size_t) = write;

static const char *base_name(const char *p) {
    const char *s = strrchr(p, '/');
    return s ? s + 1 : p;
}

static const char *reason_name(int rc) {
    switch (rc) {
    case SL_RESUME_IO:      return "read_error";
    case 1:                 return "bad_format";
    case 2:                 return "hash_mismatch";
    case 3:                 return "prev_mismatch";
    case 4:                 return "seq_gap";
    case SL_RESUME_TS_BACK: return "ts_backwards";
    default:                return "unknown";
    }
}

int al_store_open(al_store *st, const char *path, int pid) {
    sl_resume_info info;
    int rc;
    memset(st, 0, sizeof *st);
    st->fd = -1;
    rc = sl_chain_resume(&st->chain, path, &info);
    st->resume_rc = rc;

    if (rc == SL_RESUME_OK || rc == SL_RESUME_TORN) {
        st->fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (st->fd == -1) return -1;
        /* Crash mid-write: drop the partial last line so the chain continues from the last good record. */
        if (rc == SL_RESUME_TORN && ftruncate(st->fd, (off_t)info.good_bytes) == -1) { close(st->fd); st->fd = -1; return -1; }
        if (info.needs_newline && rc == SL_RESUME_OK && write(st->fd, "\n", 1) != 1) { close(st->fd); st->fd = -1; return -1; }
        if (st->chain.seq == 0)
            snprintf(st->boot_msg, sizeof st->boot_msg, "auditlogd start pid=%d new_chain", pid);
        else
            snprintf(st->boot_msg, sizeof st->boot_msg, "auditlogd start pid=%d resumed seq=%llu%s", pid,
                     (unsigned long long)st->chain.seq, rc == SL_RESUME_TORN ? " repaired=torn_tail" : "");
        return 0;
    }

    /* The existing log does not verify: keep it untouched as evidence and start a new chain. */
    {
        char old[1024];
        struct timespec now;
        clock_gettime(CLOCK_REALTIME, &now);
        snprintf(old, sizeof old, "%s.bad-%lld", path, (long long)now.tv_sec);
        if (rename(path, old) == -1) return -1;
        sl_chain_init(&st->chain);
        st->fd = open(path, O_WRONLY | O_CREAT | O_APPEND | O_EXCL, 0644);
        if (st->fd == -1) return -1;
        snprintf(st->boot_msg, sizeof st->boot_msg, "auditlogd start pid=%d new_chain reason=%s line=%llu old=%.120s",
                 pid, reason_name(rc), (unsigned long long)info.bad_line, base_name(old));
        return 0;
    }
}

int al_store_append(al_store *st, uint64_t ts_ns, const char *src, const char *type, const char *msg) {
    char line[SL_MAX_LINE + 1];
    sl_chain before = st->chain;
    off_t size_before;
    ssize_t w;
    int n;
    if (ts_ns < st->chain.last_ts_ns) ts_ns = st->chain.last_ts_ns;
    n = sl_chain_append(&st->chain, ts_ns, src, type, msg, line);
    if (n < 0) return EINVAL;
    line[n++] = '\n';
    size_before = lseek(st->fd, 0, SEEK_END);   /* O_APPEND: writes go to the end */
    w = al_store_write_fn(st->fd, line, (size_t)n);
    if (w != n) {
        /* Not (fully) written: cut any partial bytes off and roll the chain back, so the file and
         * the chain both end at the last complete record and the next append continues cleanly.
         * If the truncate fails too, the partial line is a torn tail the next start-up repairs. */
        if (w > 0 && size_before != (off_t)-1 && ftruncate(st->fd, size_before) == -1) { /* torn tail remains */ }
        st->chain = before;
        return EIO;
    }
    fdatasync(st->fd);
    return 0;
}

void al_store_close(al_store *st) {
    if (st->fd != -1) close(st->fd);
    st->fd = -1;
}
