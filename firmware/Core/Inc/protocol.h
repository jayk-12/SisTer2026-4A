#ifndef PROTOCOL_H
#define PROTOCOL_H
#include <stdint.h>
#include <stdbool.h>

/* Paket: [0xAA][LEN][CMD][PAYLOAD (LEN-1)][CRC8]; CRC8 poli 0x07 atas LEN..PAYLOAD */
#define PKT_HDR         0xAAu
#define PKT_MAX_LEN     32u
#define PKT_TIMEOUT_MS  50u

enum {
    CMD_SET_SP   = 0x01,  /* u16 setpoint (0..4095) */
    CMD_SET_PI   = 0x02,  /* float Kp, float Ki (LE) */
    CMD_SET_MODE = 0x03,  /* u8: 0=AUTO, 1=MANUAL */
    CMD_SET_DUTY = 0x04,  /* u16 duty manual (0..1000) */
    CMD_HANG     = 0x7F,  /* demo IWDG (hanya jika APP_DEMO_HANG) */
    TLM_DATA     = 0x81,
    TLM_ACK      = 0x82   /* [cmd][status] */
};
enum { ACK_OK = 0, ACK_BAD_LEN = 1, ACK_BAD_ARG = 2, ACK_UNKNOWN = 3, ACK_BUSY = 4 };

typedef enum { P_HDR, P_LEN, P_BODY, P_CRC } pstate_t;

typedef struct {
    pstate_t st;
    uint8_t  len, idx;
    uint8_t  buf[PKT_MAX_LEN + 1];  /* buf[0]=LEN, buf[1]=CMD, buf[2..]=PAYLOAD */
    uint32_t last_ms;
    uint16_t ok, crc_err, len_err, timeout_err;
} parser_t;

uint8_t  crc8(const uint8_t *d, uint8_t n);
void     parser_init(parser_t *p);
/* true bila satu paket VALID siap di p->buf (CMD di buf[1], panjang CMD+PAYLOAD = p->len) */
bool     parser_feed(parser_t *p, uint8_t b, uint32_t now_ms);
void     parser_check_timeout(parser_t *p, uint32_t now_ms);
/* Bangun paket ke out, kembalikan ukuran total */
uint8_t  packet_build(uint8_t *out, uint8_t cmd, const uint8_t *payload, uint8_t plen);

#endif
