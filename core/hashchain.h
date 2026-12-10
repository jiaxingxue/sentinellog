/* SentinelLog - hash-chained audit records (see docs/SPEC.md section 2). MIT License. */
#ifndef SL_HASHCHAIN_H
#define SL_HASHCHAIN_H
#include <stddef.h>
#include <stdint.h>

#define SL_MAX_LINE 1024
#define SL_MAX_MSG  255
#define SL_MAX_TAG  31

typedef struct {
    uint64_t seq;          /* seq of the last record written (0 = none yet) */
    char     head[65];     /* hash of the last record (64 zeros at genesis) */
} sl_chain;

void sl_chain_init(sl_chain *ch);

/* Validate a tag (src/type): 1..31 chars of [A-Za-z0-9_.-]. Returns 1 if valid. */
int sl_tag_valid(const char *s);

/* Build the next record line (no trailing newline) into out[SL_MAX_LINE].
 * Advances the chain on success. Returns line length, or -1 on invalid input. */
int sl_chain_append(sl_chain *ch, uint64_t ts_ns, const char *src, const char *type,
                    const char *msg, char *out);

/* Parse a client write "<src>|<type>|<msg>\n" (newline optional) in place.
 * Returns 0 on success and sets the three pointers into buf; -1 if malformed. */
int sl_parse_event(char *buf, size_t len, char **src, char **type, char **msg);

/* Verify one record line against the expected previous hash and seq.
 * On success returns 0 and copies the record hash into hash_out[65].
 * Error codes: 1 bad format, 2 hash mismatch, 3 prev mismatch, 4 seq gap. */
int sl_verify_line(const char *line, const char *expected_prev, uint64_t expected_seq,
                   char hash_out[65]);

#endif
