/* auditlogd log-file store: open/resume the hash chain on disk and append records.
 * Portable POSIX (open/write/fdatasync/ftruncate/rename), so the restart policy is tested on Linux
 * (qnx/auditlogd/tests/test_store.c); auditlogd.c adds the QNX resource-manager front end. */
#ifndef AL_STORE_H
#define AL_STORE_H
#include <stdint.h>
#include "../../core/hashchain.h"

typedef struct {
    int      fd;
    sl_chain chain;
    int      resume_rc;      /* sl_chain_resume() result at open */
    char     boot_msg[256];  /* msg for the BOOT record: says how the chain was (re)opened */
} al_store;

/* Open the log at path and continue its chain:
 *  - missing/empty file: new chain                     BOOT "auditlogd start pid=P new_chain"
 *  - intact file:        continue at seq N             BOOT "auditlogd start pid=P resumed seq=N"
 *  - torn last line (crash mid-write): truncate to the last good record, continue
 *                                                      BOOT "... resumed seq=N repaired=torn_tail"
 *  - verification failure (tamper/corruption) or read error: never append to it. Rename it to
 *    <path>.bad-<unix seconds> and start a new chain   BOOT "... new_chain reason=<r> line=<l> old=<name>"
 * Returns 0, or -1 (errno set) if no usable log file could be opened. */
int al_store_open(al_store *st, const char *path, int pid);

/* Append one record, flushed with fdatasync. ts_ns is clamped so it never goes below the last
 * record's (the verifier requires ts_ns non-decreasing, e.g. across a reboot with a clock step).
 * Returns 0 or an errno value (EINVAL bad event, EIO write failed). */
int al_store_append(al_store *st, uint64_t ts_ns, const char *src, const char *type, const char *msg);

void al_store_close(al_store *st);

/* Test hook: the write() used by al_store_append (default: POSIX write). */
#include <sys/types.h>
extern ssize_t (*al_store_write_fn)(int, const void *, size_t);
#endif
