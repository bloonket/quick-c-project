#ifndef SPSC_RING_H
#define SPSC_RING_H

#include <stdatomic.h>
#include <stddef.h>
#include "protocol.h"


#define SPSC_CAPACITY 1024u
_Static_assert((SPSC_CAPACITY & (SPSC_CAPACITY - 1)) == 0,
               "SPSC_CAPACITY must be a power of two");


#define SPSC_CACHE_LINE 128

struct spsc_ring {
    struct md_msg slots[SPSC_CAPACITY];
    _Alignas(SPSC_CACHE_LINE) _Atomic size_t head; 
    _Alignas(SPSC_CACHE_LINE) _Atomic size_t tail; 
};

void spsc_init(struct spsc_ring *r);
int spsc_push(struct spsc_ring *r, const struct md_msg *m);
int spsc_pop(struct spsc_ring *r, struct md_msg *out);
size_t spsc_size(const struct spsc_ring *r);

#endif /* SPSC_RING_H */
