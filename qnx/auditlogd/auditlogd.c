/* auditlogd - SentinelLog tamper-evident audit log resource manager for QNX 8.0.
 *
 * Registers /dev/auditlog. Each write() of "<src>|<type>|<msg>\n" becomes one
 * SHA-256 hash-chained JSON record appended to the log file (docs/SPEC.md).
 * read() returns "seq=<n> head=<hash>\n".
 *
 * Restart/resume: on start-up the existing log is verified and its chain continued
 * (qnx/auditlogd/al_store.c, tested on Linux). A torn last line is truncated; a log
 * that fails verification is kept as <path>.bad-<secs> and a new chain starts. The
 * BOOT record's msg says which happened.
 * Logging: plat_log() from platform/plat_qnx.c (slog2; view with `slog2info`).
 *
 * STATUS: DRAFT, not yet compiled with qcc (needs-laptop). Structure follows the QNX 8.0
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
#include "../../platform/plat.h"
#include "al_store.h"
#include "../../apps/common/sl_sched.h"
#include <sys/neutrino.h>   /* ChannelCreate, ChannelDestroy, _NTO_CHF_* */

/* QNX 8.0 Library Reference pages for the resource-manager calls below
 * (https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/...):
 *   d/dispatch_create.html  d/dispatch_context_alloc.html  d/dispatch_block.html  d/dispatch_handler.html
 *   i/iofunc_func_init.html i/iofunc_attr_init.html  i/iofunc_write_verify.html  i/iofunc_read_verify.html
 *   r/resmgr_attach.html    r/resmgr_msgget.html     s/setiov.html
 * Pattern: "Writing a Resource Manager" guide, simple single-threaded resource manager. */

#define AUDITLOGD_PRIO 20   /* SPEC section 1: SCHED_FIFO 20 */
#define MAX_EVENT 512

static resmgr_connect_funcs_t connect_funcs;
static resmgr_io_funcs_t io_funcs;
static iofunc_attr_t attr;
static al_store store;

/* Append one record (SPEC: ts_ns from CLOCK_REALTIME) and fdatasync it. Returns 0 or an errno. */
static int append_record(const char *src, const char *type, const char *msg) {
    return al_store_append(&store, plat_wall_ns(), src, type, msg);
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
                           (unsigned long long)store.chain.seq, store.chain.head);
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
    int opt, id, rc, chid;

    while ((opt = getopt(argc, argv, "o:")) != -1)
        if (opt == 'o') path = optarg;

    if (plat_set_fifo(AUDITLOGD_PRIO) != 0)
        plat_log(PLAT_WARN, "auditlogd: SCHED_FIFO %d not permitted", AUDITLOGD_PRIO);
    sl_log_sched("auditlogd");
    if (al_store_open(&store, path, (int)getpid()) == -1) {
        plat_log(PLAT_ERR, "auditlogd: cannot open log %s: %s", path, strerror(errno));
        return EXIT_FAILURE;
    }
    if (store.resume_rc != SL_RESUME_OK && store.resume_rc != SL_RESUME_TORN)
        plat_log(PLAT_WARN, "auditlogd: existing log failed verification; kept aside, new chain started");
    plat_log(PLAT_INFO, "auditlogd: %s", store.boot_msg);

    /* Run at SPEC section 1's fixed priority 20. By default a QNX server thread takes on the priority
     * of each client whose message it receives (priority inheritance), which is why Window 2's pidin
     * showed "10f" after a shell client at priority 10. _NTO_CHF_FIXED_PRIORITY turns that off for this
     * channel; _NTO_CHF_UNBLOCK and _NTO_CHF_DISCONNECT are the flags a resource manager's channel
     * needs (dispatch_create_channel() page).
     * Library Reference: ChannelCreate()
     *   https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/c/channelcreate.html
     * Library Reference: dispatch_create_channel()
     *   https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/d/dispatch_create_channel.html */
    chid = ChannelCreate(_NTO_CHF_FIXED_PRIORITY | _NTO_CHF_UNBLOCK | _NTO_CHF_DISCONNECT);
    dpp = chid == -1 ? NULL : dispatch_create_channel(chid, 0);
    if (dpp == NULL) {
        plat_log(PLAT_WARN, "auditlogd: fixed-priority channel failed (%s); using dispatch_create(), "
                 "priority will follow clients", strerror(errno));
        if (chid != -1) ChannelDestroy(chid);
        /* Library Reference: dispatch_create()
         * https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/d/dispatch_create.html */
        if ((dpp = dispatch_create()) == NULL) { plat_log(PLAT_ERR, "auditlogd: dispatch_create: %s", strerror(errno)); return EXIT_FAILURE; }
    }

    memset(&rattr, 0, sizeof rattr);
    rattr.nparts_max = 1;
    rattr.msg_max_size = 2048;

    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.write = io_write;
    io_funcs.read = io_read;
    iofunc_attr_init(&attr, S_IFNAM | 0666, NULL, NULL);

    /* Library Reference: resmgr_attach()
     * https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/r/resmgr_attach.html */
    id = resmgr_attach(dpp, &rattr, "/dev/auditlog", _FTYPE_ANY, 0, &connect_funcs, &io_funcs, &attr);
    if (id == -1) { plat_log(PLAT_ERR, "auditlogd: resmgr_attach: %s", strerror(errno)); return EXIT_FAILURE; }

    if ((rc = append_record("auditlogd", "BOOT", store.boot_msg)) != 0)
        plat_log(PLAT_ERR, "auditlogd: cannot write BOOT record: %s", strerror(rc));

    ctp = dispatch_context_alloc(dpp);
    for (;;) {
        if ((ctp = dispatch_block(ctp)) == NULL) { plat_log(PLAT_ERR, "auditlogd: dispatch_block: %s", strerror(errno)); return EXIT_FAILURE; }
        dispatch_handler(ctp);
    }
}
