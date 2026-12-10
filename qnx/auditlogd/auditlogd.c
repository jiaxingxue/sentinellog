/* auditlogd - SentinelLog tamper-evident audit log resource manager for QNX 8.0.
 *
 * Registers /dev/auditlog. Each write() of "<src>|<type>|<msg>\n" becomes one
 * SHA-256 hash-chained JSON record appended to the log file (docs/SPEC.md).
 * read() returns "seq=<n> head=<hash>\n".
 *
 * STATUS: DRAFT, not yet compiled with qcc. Structure follows the QNX 8.0
 * "Writing a Resource Manager" guide (simple single-threaded resource manager:
 * dispatch_create, iofunc_func_init, iofunc_attr_init, resmgr_attach,
 * dispatch_context_alloc, dispatch_block, dispatch_handler).
 *
 * Usage: auditlogd [-o /data/sentinellog/audit.log]
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/stat.h>

#include "../../core/hashchain.h"

#define MAX_EVENT 512

static resmgr_connect_funcs_t connect_funcs;
static resmgr_io_funcs_t io_funcs;
static iofunc_attr_t attr;
static sl_chain chain;
static int log_fd = -1;

static uint64_t wall_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    return (uint64_t)t.tv_sec * 1000000000ULL + (uint64_t)t.tv_nsec;
}

/* Append one record to the log file and fsync it. Returns 0 or an errno. */
static int append_record(const char *src, const char *type, const char *msg) {
    char line[SL_MAX_LINE + 1];
    int n = sl_chain_append(&chain, wall_ns(), src, type, msg, line);
    if (n < 0) return EINVAL;
    line[n++] = '\n';
    if (write(log_fd, line, (size_t)n) != n) return EIO;
    fdatasync(log_fd);
    return 0;
}

/* Library Reference / Resource manager guide: io_write handler pattern. */
static int io_write(resmgr_context_t *ctp, io_write_t *msg, RESMGR_OCB_T *ocb) {
    char buf[MAX_EVENT + 1];
    char *src, *type, *m;
    size_t nbytes;
    int status;

    if ((status = iofunc_write_verify(ctp, msg, ocb, NULL)) != EOK) return status;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;

    nbytes = _IO_WRITE_GET_NBYTES(msg);
    if (nbytes == 0) { _IO_SET_WRITE_NBYTES(ctp, 0); return EOK; }
    if (nbytes > MAX_EVENT) return EMSGSIZE;

    /* QNX 8.0: resmgr_msgget() reads the client's data that follows the header.
     * (If unavailable in this SDP build, resmgr_msgread() has the same signature.) */
    if (resmgr_msgget(ctp, buf, nbytes, sizeof(msg->i)) == -1) return errno;
    buf[nbytes] = '\0';

    if (sl_parse_event(buf, nbytes, &src, &type, &m) != 0) return EINVAL;
    if ((status = append_record(src, type, m)) != 0) return status;

    _IO_SET_WRITE_NBYTES(ctp, nbytes);
    ocb->attr->flags |= IOFUNC_ATTR_MTIME | IOFUNC_ATTR_CTIME;
    return EOK;
}

/* read() returns a one-line status: seq and head hash. */
static int io_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb) {
    static char status_line[128];
    size_t len, nbytes;
    int status;

    if ((status = iofunc_read_verify(ctp, msg, ocb, NULL)) != EOK) return status;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;

    len = (size_t)snprintf(status_line, sizeof status_line, "seq=%llu head=%s\n",
                           (unsigned long long)chain.seq, chain.head);
    if ((size_t)ocb->offset >= len) nbytes = 0;
    else {
        nbytes = len - (size_t)ocb->offset;
        if (nbytes > _IO_READ_GET_NBYTES(msg)) nbytes = _IO_READ_GET_NBYTES(msg);
    }
    if (nbytes) {
        SETIOV(ctp->iov, status_line + ocb->offset, nbytes);
        ocb->offset += nbytes;
    }
    _IO_SET_READ_NBYTES(ctp, nbytes);
    return _RESMGR_NPARTS(nbytes ? 1 : 0);
}

int main(int argc, char **argv) {
    const char *path = "/data/sentinellog/audit.log";
    dispatch_t *dpp;
    dispatch_context_t *ctp;
    resmgr_attr_t rattr;
    char bootmsg[64];
    int opt, id;

    while ((opt = getopt(argc, argv, "o:")) != -1)
        if (opt == 'o') path = optarg;

    /* TODO(agent B): on restart, re-read the existing file's last record to resume seq/head
     * (and log a RESTART event) instead of starting a new chain. */
    sl_chain_init(&chain);
    log_fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (log_fd == -1) { perror("auditlogd: open log"); return EXIT_FAILURE; }

    if ((dpp = dispatch_create()) == NULL) { perror("auditlogd: dispatch_create"); return EXIT_FAILURE; }

    memset(&rattr, 0, sizeof rattr);
    rattr.nparts_max = 1;
    rattr.msg_max_size = 2048;

    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.write = io_write;
    io_funcs.read = io_read;
    iofunc_attr_init(&attr, S_IFNAM | 0666, NULL, NULL);

    id = resmgr_attach(dpp, &rattr, "/dev/auditlog", _FTYPE_ANY, 0, &connect_funcs, &io_funcs, &attr);
    if (id == -1) { perror("auditlogd: resmgr_attach"); return EXIT_FAILURE; }

    snprintf(bootmsg, sizeof bootmsg, "auditlogd start pid=%d", (int)getpid());
    append_record("auditlogd", "BOOT", bootmsg);

    ctp = dispatch_context_alloc(dpp);
    for (;;) {
        if ((ctp = dispatch_block(ctp)) == NULL) { perror("auditlogd: dispatch_block"); return EXIT_FAILURE; }
        dispatch_handler(ctp);
    }
}
