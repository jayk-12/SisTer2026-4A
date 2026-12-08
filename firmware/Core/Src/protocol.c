#include "protocol.h"
#include <string.h>

uint8_t crc8(const uint8_t *d, uint8_t n)
{
    uint8_t c = 0;
    while (n--) {
        c ^= *d++;
        for (uint8_t i = 0; i < 8; i++)
            c = (c & 0x80u) ? (uint8_t)((c << 1) ^ 0x07u) : (uint8_t)(c << 1);
    }
    return c;
}

void parser_init(parser_t *p) { memset(p, 0, sizeof *p); p->st = P_HDR; }

bool parser_feed(parser_t *p, uint8_t b, uint32_t now_ms)
{
    p->last_ms = now_ms;
    switch (p->st) {
    case P_HDR:
        if (b == PKT_HDR) p->st = P_LEN;
        break;
    case P_LEN:
        if (b >= 1u && b <= PKT_MAX_LEN) {
            p->len = b; p->buf[0] = b; p->idx = 0; p->st = P_BODY;
        } else {
            p->len_err++;
            p->st = (b == PKT_HDR) ? P_LEN : P_HDR;   /* resync */
        }
        break;
    case P_BODY:
        p->buf[1u + p->idx++] = b;
        if (p->idx == p->len) p->st = P_CRC;
        break;
    case P_CRC:
        p->st = P_HDR;
        if (crc8(p->buf, (uint8_t)(p->len + 1u)) == b) { p->ok++; return true; }
        p->crc_err++;
        break;
    }
    return false;
}

void parser_check_timeout(parser_t *p, uint32_t now_ms)
{
    if (p->st != P_HDR && (now_ms - p->last_ms) > PKT_TIMEOUT_MS) {
        p->st = P_HDR;
        p->timeout_err++;
    }
}

uint8_t packet_build(uint8_t *out, uint8_t cmd, const uint8_t *payload, uint8_t plen)
{
    out[0] = PKT_HDR;
    out[1] = (uint8_t)(1u + plen);
    out[2] = cmd;
    if (plen) memcpy(&out[3], payload, plen);
    out[3 + plen] = crc8(&out[1], (uint8_t)(2u + plen));
    return (uint8_t)(4u + plen);
}
