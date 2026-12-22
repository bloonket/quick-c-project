#ifndef NET_UDP_H
#define NET_UDP_H

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include "spsc_ring.h"

enum full_policy {
    FULL_WAIT, 
    FULL_DROP, 
};

struct feed_stats {
    uint64_t dropped;  
    uint64_t malformed; 
};


void feed_buffer(struct spsc_ring *r, const uint8_t *buf, size_t len,
                 enum full_policy policy, const atomic_int *running,
                 struct feed_stats *st);

int replay_file(const char *path, struct spsc_ring *r,
                const atomic_int *running, struct feed_stats *st);


int udp_open(uint16_t port);

#endif /* NET_UDP_H */
