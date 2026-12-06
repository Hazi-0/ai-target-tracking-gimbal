/* protocol.h - ESP32-CAM -> STM32 hedef paketi
 *
 * Paket (12 bayt, little-endian):
 *   AA 55 | tip | uzunluk | x(u16) | y(u16) | guven(u8) | sayac(u8) | CRC16
 *   CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF), tip..veri sonu uzerinden.
 */
#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>
#include <stdbool.h>

#define PROTO_SYNC1        0xAA
#define PROTO_SYNC2        0x55
#define PROTO_MSG_TARGET   0x01
#define PROTO_TARGET_LEN   6
#define PROTO_MAX_PAYLOAD  32

typedef struct {
  uint16_t x;      /* 0..1000 */
  uint16_t y;      /* 0..1000 */
  uint8_t  conf;   /* 0..100, 0 = hedef yok */
  uint8_t  seq;    /* kare sayaci */
} target_msg_t;

typedef struct {
  uint8_t  state;
  uint8_t  idx;
  uint8_t  frame[2 + PROTO_MAX_PAYLOAD];   /* tip, uzunluk, veri */
  uint16_t crc_rx;
  uint32_t ok_count;
  uint32_t crc_errors;
} proto_parser_t;

uint16_t proto_crc16(const uint8_t *data, uint16_t len);
void     proto_init(proto_parser_t *p);
/* Her gelen bayt icin cagir. Gecerli bir hedef paketi tamamlaninca true doner. */
bool     proto_feed(proto_parser_t *p, uint8_t b, target_msg_t *out);

#endif

