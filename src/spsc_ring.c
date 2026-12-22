#include "spsc_ring.h"

//yeah ig this is what for? Oh operating the ring queue, right?
void spsc_init(struct spsc_ring *r) {
    atomic_init(&r->head, 0);
    atomic_init(&r->tail, 0);
}

//hell yeah did stuff like this on leetcode, should sitll go into nitpick comments about it
int spsc_push(struct spsc_ring *r, const struct md_msg *m) {
    size_t tail = atomic_load_explicit(&r->tail, memory_order_relaxed);
    size_t next = (tail + 1) & (SPSC_CAPACITY - 1);
    size_t head = atomic_load_explicit(&r->head, memory_order_acquire);
    if (next == head) return -1; /* full */
    r->slots[tail] = *m;
    atomic_store_explicit(&r->tail, next, memory_order_release);
    return 0;
}

//yeah poopping it hell yeah
int spsc_pop(struct spsc_ring *r, struct md_msg *out) {
    size_t head = atomic_load_explicit(&r->head, memory_order_relaxed);
    size_t tail = atomic_load_explicit(&r->tail, memory_order_acquire);
    if (head == tail) return -1; /* empty */
    *out = r->slots[head];
    atomic_store_explicit(&r->head, (head + 1) & (SPSC_CAPACITY - 1),
                          memory_order_release);
    return 0;
}

//and this keeps the size saved so we know where the tail and head are, bc single size one would be too limiting etc. etc. issues from that, lets expand on that
size_t spsc_size(const struct spsc_ring *r) {
    size_t head = atomic_load_explicit(&r->head, memory_order_acquire);
    size_t tail = atomic_load_explicit(&r->tail, memory_order_acquire);
    return (tail - head) & (SPSC_CAPACITY - 1);
}
