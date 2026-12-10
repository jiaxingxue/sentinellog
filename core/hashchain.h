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
    uint64_t last_ts_ns;   /* ts_ns of the last record (0 = none yet) */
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

/* ---- Resume an existing log (auditlogd restart) ---------------------------- */

#define SL_RESUME_OK        0  /* chain resumed (or fresh: missing/empty file)    */
#define SL_RESUME_IO       -1  /* file exists but could not be read               */
/* 1..4: a record failed sl_verify_line (bad format, hash, prev, seq gap)         */
#define SL_RESUME_TS_BACK   5  /* a record's ts_ns is lower than the one before   */
#define SL_RESUME_TORN      6  /* last line is unterminated and does not verify   */

typedef struct {
    uint64_t records;      /* records that verified */
    uint64_t bad_line;     /* 1-based line of the first failure, 0 if none */
    long     good_bytes;   /* file offset just after the last good record */
    int      needs_newline;/* last good record has no trailing '\n': write one first */
} sl_resume_info;

/* Re-open the chain stored in the log file at `path` so new records continue it.
 * The whole file is verified (same rules as host/verify.py: hash, prev, seq,
 * ts_ns non-decreasing); a log of N records costs N SHA-256 calls at start-up.
 *
 * On EVERY return, *ch holds the state after the last record that verified
 * (genesis if none) and info (may be NULL) says where that record ends, so the
 * caller can choose a policy: e.g. on SL_RESUME_TORN (crash mid-write) truncate
 * the file to info->good_bytes and continue; on a verification failure refuse to
 * append, or start a new file. A missing or empty file returns SL_RESUME_OK with
 * a genesis chain. Portable C99 stdio only. */
int sl_chain_resume(sl_chain *ch, const char *path, sl_resume_info *info);

#endif
