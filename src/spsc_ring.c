#include "spsc_ring.h"

void spsc_init(struct spsc_ring *r) {
    atomic_init(&r->head, 0);
    atomic_init(&r->tail, 0);
}

int spsc_push(struct spsc_ring *r, const struct md_msg *m) {
    size_t tail = atomic_load_explicit(&r->tail, memory_order_relaxed);
    size_t next = (tail + 1) & (SPSC_CAPACITY - 1);
    /* Acquire pairs with the release in spsc_pop: the slot is free to reuse. */
    size_t head = atomic_load_explicit(&r->head, memory_order_acquire);
    if (next == head) return -1; /* full */
    r->slots[tail] = *m;
    /* Release publishes the slot contents to the consumer. */
    atomic_store_explicit(&r->tail, next, memory_order_release);
    return 0;
}

int spsc_pop(struct spsc_ring *r, struct md_msg *out) {
    size_t head = atomic_load_explicit(&r->head, memory_order_relaxed);
    size_t tail = atomic_load_explicit(&r->tail, memory_order_acquire);
    if (head == tail) return -1; /* empty */
    *out = r->slots[head];
    atomic_store_explicit(&r->head, (head + 1) & (SPSC_CAPACITY - 1),
                          memory_order_release);
    return 0;
}

size_t spsc_size(const struct spsc_ring *r) {
    size_t head = atomic_load_explicit(&r->head, memory_order_acquire);
    size_t tail = atomic_load_explicit(&r->tail, memory_order_acquire);
    return (tail - head) & (SPSC_CAPACITY - 1);
}
