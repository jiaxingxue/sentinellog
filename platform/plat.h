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

/* Message channels (TODO agent B / lead): name_attach/MsgSend on QNX, UNIX datagram sockets on POSIX.
 * typedef struct plat_chan plat_chan;
 * plat_chan *plat_chan_server(const char *name);
 * plat_chan *plat_chan_connect(const char *name);
 * int plat_send(plat_chan *c, const void *buf, size_t len);
 * int plat_recv(plat_chan *c, void *buf, size_t cap);   // returns bytes or -1
 */

#endif
