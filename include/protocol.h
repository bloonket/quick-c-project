#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

/* Wire format: little-endian, packed, 24 bytes per message.
 * Decoding goes through explicit byte shifts, so it is independent of host
 * endianness and safe on unaligned buffers. */

#define MSG_MAGIC 0x4D444E31u /* "MDN1" */

enum msg_type {
    MSG_ADD    = 1,
    MSG_MODIFY = 2,
    MSG_DELETE = 3,
    MSG_TRADE  = 4,
};

#define MSG_FLAG_ASK 0x1u /* flags bit 0: 0 = bid, 1 = ask */

struct __attribute__((packed)) md_msg {
    uint32_t magic;      /* MSG_MAGIC */
    uint32_t seq;        /* monotonically increasing per feed */
    uint16_t symbol_id;  /* 0..MAX_SYMBOLS-1 */
    uint8_t  type;       /* enum msg_type */
    uint8_t  flags;
    int64_t  price;      /* fixed-point, price * 10000 */
    uint32_t qty;
};

#define MD_MSG_SIZE 24u
_Static_assert(sizeof(struct md_msg) == MD_MSG_SIZE, "md_msg must match wire size");

/* Portable little-endian helpers (macOS has no <endian.h>). */
static inline uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}
static inline uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint64_t rd_le64(const uint8_t *p) {
    return (uint64_t)rd_le32(p) | ((uint64_t)rd_le32(p + 4) << 32);
}

/* Decode a wire buffer into md_msg. Returns 0 on success, -1 on malformed. */
static inline int md_msg_decode(const uint8_t *buf, size_t len, struct md_msg *out) {
    if (len < MD_MSG_SIZE) return -1;
    uint32_t magic = rd_le32(buf + 0);
    if (magic != MSG_MAGIC) return -1;
    out->magic     = magic;
    out->seq       = rd_le32(buf + 4);
    out->symbol_id = rd_le16(buf + 8);
    out->type      = buf[10];
    out->flags     = buf[11];
    out->price     = (int64_t)rd_le64(buf + 12);
    out->qty       = rd_le32(buf + 20);
    if (out->type < MSG_ADD || out->type > MSG_TRADE) return -1;
    return 0;
}

#endif /* PROTOCOL_H */
