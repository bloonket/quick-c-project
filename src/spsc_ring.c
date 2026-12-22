#include "spsc_ring.h"

// sets the ring queue to empty, since both point at 0th slot (smart way to describe why its 0?)
void spsc_init(struct spsc_ring *r) {
    atomic_init(&r->head, 0);
    atomic_init(&r->tail, 0);
}

//lets talk about also the importance of getting the operations right in right order
//i can see your extra coments about this, help me go into nitpicky amount of detail about this function
int spsc_push(struct spsc_ring *r, const struct md_msg *m) {
    size_t tail = atomic_load_explicit(&r->tail, memory_order_relaxed);
    size_t next = (tail + 1) & (SPSC_CAPACITY - 1);
    size_t head = atomic_load_explicit(&r->head, memory_order_acquire);
    if (next == head) return -1;
    r->slots[tail] = *m;
    atomic_store_explicit(&r->tail, next, memory_order_release);
    return 0;
}

//here too, help me desecribe why anything happens in the order it happens etc.
int spsc_pop(struct spsc_ring *r, struct md_msg *out) {
    size_t head = atomic_load_explicit(&r->head, memory_order_relaxed);
    size_t tail = atomic_load_explicit(&r->tail, memory_order_acquire);
    if (head == tail) return -1; 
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
