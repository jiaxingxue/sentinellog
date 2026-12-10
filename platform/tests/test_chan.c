/* Linux test for the plat_chan_* API (POSIX dev stand-in, platform/plat_posix.c).
 * This does not test the QNX implementation; that needs a laptop window. */
#define _POSIX_C_SOURCE 200809L
#include "../plat.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static int pass, fail;
#define CHECK(cond, what) do { if (cond) pass++; else { fail++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, what); } } while (0)

#define NMSG 200

int main(void) {
    char name[32], buf[PLAT_CHAN_MAX + 64], big[PLAT_CHAN_MAX + 1];
    plat_chan *srv, *cli;
    pid_t pid;
    int i, n, status, in_order = 1;

    snprintf(name, sizeof name, "test-%ld", (long)getpid());

    /* invalid names */
    errno = 0; CHECK(plat_chan_server("") == NULL && errno == EINVAL, "empty name rejected");
    errno = 0; CHECK(plat_chan_server("a/b") == NULL && errno == EINVAL, "slash rejected");
    errno = 0; CHECK(plat_chan_server("0123456789012345678901234567890123") == NULL && errno == EINVAL, "long name rejected");

    /* connect before any server exists */
    CHECK(plat_chan_connect(name) == NULL, "connect without server fails");

    srv = plat_chan_server(name);
    CHECK(srv != NULL, "server attach");
    if (!srv) goto out;

    /* same-process round trip */
    cli = plat_chan_connect(name);
    CHECK(cli != NULL, "client connect");
    if (cli) {
        CHECK(plat_send(cli, "hello", 5) == 0, "send");
        n = plat_recv(srv, buf, sizeof buf);
        CHECK(n == 5 && memcmp(buf, "hello", 5) == 0, "recv matches");

        CHECK(plat_send(cli, "", 0) == 0, "send empty");
        CHECK(plat_recv(srv, buf, sizeof buf) == 0, "recv empty");

        memset(big, 'x', sizeof big);
        errno = 0; CHECK(plat_send(cli, big, sizeof big) == -1 && errno == EMSGSIZE, "oversize send rejected");
        CHECK(plat_send(cli, big, PLAT_CHAN_MAX) == 0, "max-size send");
        CHECK(plat_recv(srv, buf, sizeof buf) == PLAT_CHAN_MAX, "max-size recv");

        CHECK(plat_send(cli, "0123456789", 10) == 0, "send for truncation");
        errno = 0; CHECK(plat_recv(srv, buf, 4) == -1 && errno == EMSGSIZE, "short buffer -> EMSGSIZE");

        errno = 0; CHECK(plat_send(srv, "x", 1) == -1 && errno == EINVAL, "send on server end rejected");
        errno = 0; CHECK(plat_recv(cli, buf, sizeof buf) == -1 && errno == EINVAL, "recv on client end rejected");
        plat_chan_close(cli);
    }

    /* cross-process: child sends NMSG numbered messages, parent receives them in order */
    pid = fork();
    if (pid == 0) {
        plat_chan *c = plat_chan_connect(name);
        int k, rc = 0;
        if (!c) _exit(2);
        for (k = 0; k < NMSG; k++) {
            char m[32];
            int len = snprintf(m, sizeof m, "sample %d", k);
            if (plat_send(c, m, (size_t)len) != 0) rc = 3;
        }
        plat_chan_close(c);
        _exit(rc);
    }
    CHECK(pid > 0, "fork");
    if (pid > 0) {
        for (i = 0; i < NMSG; i++) {
            char want[32];
            int wl = snprintf(want, sizeof want, "sample %d", i);
            n = plat_recv(srv, buf, sizeof buf);
            if (n != wl || memcmp(buf, want, (size_t)wl) != 0) in_order = 0;
        }
        CHECK(in_order, "cross-process messages arrive complete and in order");
        CHECK(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0, "child sender ok");
    }

    plat_chan_close(srv);
    snprintf(buf, sizeof buf, "/tmp/sentinellog-%s", name);
    CHECK(access(buf, F_OK) == -1, "server close removes name");
    CHECK(plat_chan_connect(name) == NULL, "connect after close fails");
out:
    printf("test_chan: %d passed, %d failed\n", pass, fail);
    return fail ? 1 : 0;
}
