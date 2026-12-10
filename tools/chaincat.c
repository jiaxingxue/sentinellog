/* chaincat - dev helper: read "src|type|msg" lines on stdin, write hash-chained
 * records to stdout. Same core code auditlogd uses. Used by host tests and the
 * Linux end-to-end check. Usage: printf 'a|BOOT|hi\n' | ./chaincat > audit.log */
#include "../core/hashchain.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <stdint.h>

int main(int argc, char **argv) {
    sl_chain ch;
    char in[SL_MAX_LINE], out[SL_MAX_LINE];
    uint64_t fake_ts = 1000000000ULL;
    int use_fake = (argc > 1 && strcmp(argv[1], "--fake-time") == 0);
    sl_chain_init(&ch);
    while (fgets(in, sizeof in, stdin)) {
        char *s, *t, *m;
        uint64_t ts;
        struct timespec now;
        if (sl_parse_event(in, strlen(in), &s, &t, &m) != 0) {
            fprintf(stderr, "chaincat: malformed event skipped\n");
            continue;
        }
        if (use_fake) { ts = fake_ts; fake_ts += 10000000ULL; }
        else { clock_gettime(CLOCK_REALTIME, &now); ts = (uint64_t)now.tv_sec * 1000000000ULL + (uint64_t)now.tv_nsec; }
        if (sl_chain_append(&ch, ts, s, t, m, out) < 0) { fprintf(stderr, "chaincat: append failed\n"); return 1; }
        puts(out);
    }
    return 0;
}
