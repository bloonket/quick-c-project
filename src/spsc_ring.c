#include "spsc_ring.h"

// Sets the ring to empty.
void spsc_init(struct spsc_ring *r) {
    atomic_init(&r->head, 0);
    atomic_init(&r->tail, 0);
}

// Main thread only (producer). Returns 0 when ok, -1 if the ring is full.
// The order matters: write the message first, THEN move tail. The other way round, the consumer
// could read a half-written message.
int spsc_push(struct spsc_ring *r, const struct md_msg *m) {
    size_t tail = atomic_load_explicit(&r->tail, memory_order_relaxed); // where we write
    // Fast version of % 1024, only works because the capacity is a power of two
    size_t next = (tail + 1) & (SPSC_CAPACITY - 1); // after slot 1023 comes slot 0 = ring
    size_t head = atomic_load_explicit(&r->head, memory_order_acquire); // acquire: if a slot looks free, the consumer is really done copying it
    // Full. One slot always stays empty, otherwise full and empty would look the same
    if (next == head) return -1; // the caller decides: wait or drop
    r->slots[tail] = *m; // copies the whole message, so the caller can reuse m
    // Release: publishes the message, pairs with the acquire in spsc_pop
    atomic_store_explicit(&r->tail, next, memory_order_release); // from now on the consumer can see it
    return 0; // pushed
}

// Second thread only (consumer). Returns 0, or -1 if the ring is empty.
// Mirror of push: copy the message out first, THEN move head. The other way round, the producer
// could overwrite the message while we are still copying it.
int spsc_pop(struct spsc_ring *r, struct md_msg *out) {
    // Relaxed is enough, only this thread writes head
    size_t head = atomic_load_explicit(&r->head, memory_order_relaxed); // where we read
    size_t tail = atomic_load_explicit(&r->tail, memory_order_acquire); // acquire: if we see the new tail, we also see the whole message
    // Empty
    if (head == tail) return -1; // nothing to read, the caller tries again later
    *out = r->slots[head]; // copy it out while the slot is still ours
    // Release: the slot is free again, pairs with the acquire in spsc_push
    atomic_store_explicit(&r->head, (head + 1) & (SPSC_CAPACITY - 1), // move to the next slot, wraps like in push
                          memory_order_release); // the producer may now reuse the slot
    return 0; // got one
}

// Calculates the size from head and tail, nothing is saved. A shared size counter would have to be
// written by both threads, which is slower; this way each index has only one writer.
// Just a snapshot while both threads are running. Only the tests use this.
size_t spsc_size(const struct spsc_ring *r) {
    size_t head = atomic_load_explicit(&r->head, memory_order_acquire); // two separate reads, so it can already be outdated
    size_t tail = atomic_load_explicit(&r->tail, memory_order_acquire); // the other thread may have moved in between
    return (tail - head) & (SPSC_CAPACITY - 1); // the & handles wrap-around: head 1020, tail 4 = 8 messages
}
