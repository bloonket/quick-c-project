#ifndef SPSC_RING_H
#define SPSC_RING_H

#include <stdatomic.h>
#include <stddef.h>
#include "protocol.h"

/* Fixed-capacity lock-free single-producer single-consumer ring.
 * Capacity must be a power of two. One slot is kept empty to
 * distinguish full from empty. */

#define SPSC_CAPACITY 1024u
_Static_assert((SPSC_CAPACITY & (SPSC_CAPACITY - 1)) == 0,
               "SPSC_CAPACITY must be a power of two");

/* head and tail are 128 bytes apart: Apple Silicon has 128-byte cache lines
 * (x86-64 has 64), so this avoids false sharing on both. */
#define SPSC_CACHE_LINE 128

struct spsc_ring {
    struct md_msg slots[SPSC_CAPACITY];
    _Alignas(SPSC_CACHE_LINE) _Atomic size_t head; /* written by consumer only */
    _Alignas(SPSC_CACHE_LINE) _Atomic size_t tail; /* written by producer only */
};

void spsc_init(struct spsc_ring *r);
/* Producer only. Returns 0 on success, -1 if full (caller decides policy). */
int spsc_push(struct spsc_ring *r, const struct md_msg *m);
/* Consumer only. Returns 0 on success, -1 if empty. */
int spsc_pop(struct spsc_ring *r, struct md_msg *out);
/* A snapshot; only exact when neither thread is active. */
size_t spsc_size(const struct spsc_ring *r);

#endif /* SPSC_RING_H */
