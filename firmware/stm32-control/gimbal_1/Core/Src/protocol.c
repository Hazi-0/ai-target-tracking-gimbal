/* protocol.c - bayt bayt calisan paket ayristirici */
#include "protocol.h"

enum { S_SYNC1, S_SYNC2, S_TYPE, S_LEN, S_DATA, S_CRC_L, S_CRC_H };

uint16_t proto_crc16(const uint8_t *data, uint16_t len)
{
  uint16_t crc = 0xFFFF;
  while (len--) {
    crc ^= (uint16_t)(*data++) << 8;
    for (int i = 0; i < 8; i++)
      crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
  }
  return crc;
}

void proto_init(proto_parser_t *p)
{
  p->state = S_SYNC1;
  p->idx = 0;
  p->ok_count = 0;
  p->crc_errors = 0;
}

bool proto_feed(proto_parser_t *p, uint8_t b, target_msg_t *out)
{
  switch (p->state) {
  case S_SYNC1:
    if (b == PROTO_SYNC1) p->state = S_SYNC2;
    break;
  case S_SYNC2:
    if (b == PROTO_SYNC2)      p->state = S_TYPE;
    else if (b != PROTO_SYNC1) p->state = S_SYNC1;   /* AA AA 55 durumunu kacirma */
    break;
  case S_TYPE:
    p->frame[0] = b;
    p->state = S_LEN;
    break;
  case S_LEN:
    if (b > PROTO_MAX_PAYLOAD) { p->state = S_SYNC1; break; }  /* bozuk uzunluk */
    p->frame[1] = b;
    p->idx = 0;
    p->state = (b == 0) ? S_CRC_L : S_DATA;
    break;
  case S_DATA:
    p->frame[2 + p->idx++] = b;
    if (p->idx >= p->frame[1]) p->state = S_CRC_L;
    break;
  case S_CRC_L:
    p->crc_rx = b;
    p->state = S_CRC_H;
    break;
  case S_CRC_H: {
    p->crc_rx |= (uint16_t)b << 8;
    p->state = S_SYNC1;
    uint8_t len = p->frame[1];
    if (proto_crc16(p->frame, (uint16_t)(2 + len)) != p->crc_rx) {
      p->crc_errors++;
      return false;
    }
    if (p->frame[0] != PROTO_MSG_TARGET || len != PROTO_TARGET_LEN)
      return false;                       /* gecerli ama bilinmeyen mesaj */
    const uint8_t *d = &p->frame[2];
    out->x    = (uint16_t)(d[0] | (d[1] << 8));
    out->y    = (uint16_t)(d[2] | (d[3] << 8));
    out->conf = d[4];
    out->seq  = d[5];
    p->ok_count++;
    return true;
  }
  }
  return false;
}


