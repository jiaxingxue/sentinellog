/* SentinelLog platform layer (docs/SPEC.md section 4).
 * QNX-specific calls live ONLY in plat_qnx.c and qnx/auditlogd/.
 * plat_posix.c is a development stand-in for Linux; submission evidence comes from QNX runs. */
#ifndef SL_PLAT_H
#define SL_PLAT_H
#include <stddef.h>
#include <stdint.h>

enum { PLAT_INFO = 0, PLAT_WARN = 1, PLAT_ERR = 2 };

uint64_t plat_now_ns(void);                       /* CLOCK_MONOTONIC */
uint64_t plat_wall_ns(void);                      /* CLOCK_REALTIME */
int      plat_set_fifo(int prio);                 /* 0 ok, -1 failed (POSIX: best effort) */
int      plat_periodic_start(uint64_t period_ns); /* 0 ok */
/* Block until the next period. Returns how many periods late we woke (0 = on time). */
int      plat_periodic_wait(void);
void     plat_log(int level, const char *fmt, ...);

/* Message channels (docs/SPEC.md section 4). One-way, message-oriented, one message per call.
 * QNX:   name_attach()/name_open() + MsgSend()/MsgReceive()/MsgReply()  (plat_qnx.c, agent B)
 * POSIX: UNIX datagram socket bound at /tmp/sentinellog-<name>        (plat_posix.c, dev only)
 * name: 1-31 chars of [A-Za-z0-9_.-]. Messages are at most PLAT_CHAN_MAX bytes.
 * On QNX the server replies to each message as soon as it is received, so plat_send() returns
 * once the server has the message; on POSIX it returns once the kernel has queued it. */
#define PLAT_CHAN_MAX 512

typedef struct plat_chan plat_chan;

plat_chan *plat_chan_server(const char *name);  /* NULL on error (errno set) */
plat_chan *plat_chan_connect(const char *name); /* NULL if no server is attached yet (errno set) */
/* Client side. 0 ok, -1 error (errno set; EMSGSIZE if len > PLAT_CHAN_MAX, ECONNREFUSED/ENOENT if
 * the server is gone). Blocks while the server's queue is full. */
int  plat_send(plat_chan *c, const void *buf, size_t len);
/* Server side. Blocks for the next message. Returns its length, or -1 (errno set; EMSGSIZE if the
 * message did not fit in cap, in which case it is discarded). Retries on EINTR. */
int  plat_recv(plat_chan *c, void *buf, size_t cap);
/* Closes either end. Closing the server end removes the name. NULL is ignored. */
void plat_chan_close(plat_chan *c);

#endif
