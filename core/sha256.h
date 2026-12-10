/* SentinelLog - minimal SHA-256 (FIPS 180-4). MIT License. */
#ifndef SL_SHA256_H
#define SL_SHA256_H
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t  buf[64];
    size_t   buflen;
} sl_sha256_ctx;

void sl_sha256_init(sl_sha256_ctx *c);
void sl_sha256_update(sl_sha256_ctx *c, const void *data, size_t len);
void sl_sha256_final(sl_sha256_ctx *c, uint8_t out[32]);
/* One-shot: writes 64 lowercase hex chars + NUL into hex_out[65]. */
void sl_sha256_hex(const void *data, size_t len, char hex_out[65]);

#endif
