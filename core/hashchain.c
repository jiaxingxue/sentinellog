/* SentinelLog - hash-chained audit records (see docs/SPEC.md section 2). MIT License. */
#include "hashchain.h"
#include "sha256.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <inttypes.h>
#include <errno.h>

void sl_chain_init(sl_chain *ch) {
    ch->seq = 0;
    memset(ch->head, '0', 64);
    ch->head[64] = '\0';
    ch->last_ts_ns = 0;
}

int sl_tag_valid(const char *s) {
    size_t n = 0;
    if (!s) return 0;
    for (; s[n]; n++) {
        char c = s[n];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '_' || c == '.' || c == '-'))
            return 0;
        if (n >= SL_MAX_TAG) return 0;
    }
    return n >= 1;
}

/* JSON-escape msg into out (capacity cap). Returns bytes written or -1. */
static int json_escape(const char *msg, char *out, size_t cap) {
    size_t o = 0, i;
    for (i = 0; msg[i]; i++) {
        unsigned char c = (unsigned char)msg[i];
        char tmp[8];
        const char *w = tmp;
        size_t wl;
        if (c == '"')       w = "\\\"";
        else if (c == '\\') w = "\\\\";
        else if (c == '\n') w = "\\n";
        else if (c < 0x20)  { snprintf(tmp, sizeof tmp, "\\u%04x", c); }
        else                { tmp[0] = (char)c; tmp[1] = '\0'; }
        wl = strlen(w);
        if (o + wl >= cap) return -1;
        memcpy(out + o, w, wl);
        o += wl;
    }
    out[o] = '\0';
    return (int)o;
}

int sl_chain_append(sl_chain *ch, uint64_t ts_ns, const char *src, const char *type,
                    const char *msg, char *out) {
    char esc[SL_MAX_MSG * 6 + 1];
    char hash[65];
    int n;
    if (!sl_tag_valid(src) || !sl_tag_valid(type) || !msg || strlen(msg) > SL_MAX_MSG)
        return -1;
    if (json_escape(msg, esc, sizeof esc) < 0) return -1;
    n = snprintf(out, SL_MAX_LINE,
                 "{\"seq\":%" PRIu64 ",\"ts_ns\":%" PRIu64 ",\"src\":\"%s\",\"type\":\"%s\","
                 "\"msg\":\"%s\",\"prev\":\"%s\"",
                 ch->seq + 1, ts_ns, src, type, esc, ch->head);
    if (n < 0 || n + 77 >= SL_MAX_LINE) return -1;  /* 77 = ,"hash":"<64>"} */
    sl_sha256_hex(out, (size_t)n, hash);
    n += snprintf(out + n, SL_MAX_LINE - (size_t)n, ",\"hash\":\"%s\"}", hash);
    ch->seq += 1;
    memcpy(ch->head, hash, 65);
    ch->last_ts_ns = ts_ns;
    return n;
}

int sl_parse_event(char *buf, size_t len, char **src, char **type, char **msg) {
    char *p1, *p2;
    if (len == 0) return -1;
    if (buf[len - 1] == '\n') buf[--len] = '\0'; else buf[len] = '\0';
    p1 = memchr(buf, '|', len);
    if (!p1) return -1;
    p2 = memchr(p1 + 1, '|', len - (size_t)(p1 + 1 - buf));
    if (!p2) return -1;
    *p1 = '\0';
    *p2 = '\0';
    *src = buf; *type = p1 + 1; *msg = p2 + 1;
    if (!sl_tag_valid(*src) || !sl_tag_valid(*type) || strlen(*msg) > SL_MAX_MSG) return -1;
    return 0;
}

static int is_hex64(const char *s) {
    int i;
    for (i = 0; i < 64; i++)
        if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return 0;
    return 1;
}

int sl_verify_line(const char *line, const char *expected_prev, uint64_t expected_seq,
                   char hash_out[65]) {
    static const char HKEY[] = ",\"hash\":\"";
    size_t len = strlen(line), hk = sizeof HKEY - 1, body_len;
    const char *hp, *pp;
    char calc[65];
    unsigned long long seq;
    while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) len--;
    if (len < hk + 64 + 2 || line[len - 1] != '}' || line[len - 2] != '"') return 1;
    body_len = len - (hk + 64 + 2);
    if (strncmp(line + body_len, HKEY, hk) != 0) return 1;
    hp = line + body_len + hk;
    if (!is_hex64(hp)) return 1;
    if (sscanf(line, "{\"seq\":%llu,", &seq) != 1) return 1;
    /* prev must be the last field of the body: ...,"prev":"<64 hex>" */
    pp = strstr(line, ",\"prev\":\"");
    if (!pp || (size_t)(pp - line) + 9 + 64 + 1 != body_len || !is_hex64(pp + 9)) return 1;
    sl_sha256_hex(line, body_len, calc);
    memcpy(hash_out, hp, 64);
    hash_out[64] = '\0';
    if (strcmp(calc, hash_out) != 0) return 2;
    if (strncmp(pp + 9, expected_prev, 64) != 0) return 3;
    if ((uint64_t)seq != expected_seq) return 4;
    return 0;
}

int sl_chain_resume(sl_chain *ch, const char *path, sl_resume_info *info) {
    sl_resume_info tmp;
    sl_chain good;
    FILE *f;
    char line[SL_MAX_LINE + 2], hash[65];
    long offset = 0;
    uint64_t lineno = 0;
    int rc = SL_RESUME_OK;

    if (!info) info = &tmp;
    memset(info, 0, sizeof *info);
    sl_chain_init(&good);
    *ch = good;

    f = fopen(path, "rb");
    if (!f) return errno == ENOENT ? SL_RESUME_OK : SL_RESUME_IO;

    while (fgets(line, sizeof line, f)) {
        size_t len = strlen(line);
        int terminated = len > 0 && line[len - 1] == '\n';
        unsigned long long seq, ts;
        int r;
        lineno++;
        /* blank lines are skipped, as host/verify.py does */
        if (strspn(line, "\r\n") == len) { offset += (long)len; continue; }
        if (!terminated && !feof(f)) {             /* longer than any valid record */
            rc = 1; info->bad_line = lineno; break;
        }
        r = sl_verify_line(line, good.head, good.seq + 1, hash);
        if (r == 0 && sscanf(line, "{\"seq\":%llu,\"ts_ns\":%llu,", &seq, &ts) != 2) r = 1;
        if (r == 0 && good.seq > 0 && (uint64_t)ts < good.last_ts_ns) r = SL_RESUME_TS_BACK;
        if (r != 0) {
            rc = (!terminated && r != SL_RESUME_TS_BACK) ? SL_RESUME_TORN : r;
            info->bad_line = lineno;
            break;
        }
        good.seq = (uint64_t)seq;
        memcpy(good.head, hash, 65);
        good.last_ts_ns = (uint64_t)ts;
        offset += (long)len;
        info->records++;
        info->good_bytes = offset;
        info->needs_newline = !terminated;
    }
    if (rc == SL_RESUME_OK && ferror(f)) rc = SL_RESUME_IO;
    fclose(f);
    *ch = good;
    return rc;
}
