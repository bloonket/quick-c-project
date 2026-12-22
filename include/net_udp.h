#ifndef NET_UDP_H
#define NET_UDP_H

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include "spsc_ring.h"

enum full_policy {
    FULL_WAIT, /* replay: a file can wait, so never lose data */
    FULL_DROP, /* live: drop and count rather than stall the socket */
};

struct feed_stats {
    uint64_t dropped;   /* valid messages lost because the ring was full */
    uint64_t malformed; /* bad magic, bad type, or truncated */
};

/* Decode every message in buf and push it into the ring. */
void feed_buffer(struct spsc_ring *r, const uint8_t *buf, size_t len,
                 enum full_policy policy, const atomic_int *running,
                 struct feed_stats *st);

/* Replay a whole file. Returns 0 on success, -1 on I/O error. */
int replay_file(const char *path, struct spsc_ring *r,
                const atomic_int *running, struct feed_stats *st);

/* Bind a UDP socket with a receive timeout. Returns the fd, or -1. */
int udp_open(uint16_t port);

#endif /* NET_UDP_H */
