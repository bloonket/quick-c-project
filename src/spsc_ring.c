#include "spsc_ring.h"

// Sets the ring to empty.
void spsc_init(struct spsc_ring *r) {
    atomic_init(&r->head, 0);
    atomic_init(&r->tail, 0);
}

// Main thread only. Returns 0 when pushed, -1 if the ring is full.
// Writes the message first, then move tail. Otherwise, the consumer
// could read a half-written message.
int spsc_push(struct spsc_ring *r, const struct md_msg *m) {
    size_t tail = atomic_load_explicit(&r->tail, memory_order_relaxed); // where new data is getting written
    // Fast version of % 1024, only works because the capacity is a power of two
    size_t next = (tail + 1) & (SPSC_CAPACITY - 1); // after slot 1023 comes slot 0
    size_t head = atomic_load_explicit(&r->head, memory_order_acquire); // acquire: if a slot looks free, the consumer is really done copying it
    // Full. One slot always stays empty, otherwise full and empty would look the same
    if (next == head) return -1; // the caller decides: wait or drop
    r->slots[tail] = *m; // copies the whole message, so the caller can reuse m
    // Release: publishes the message, pairs with the acquire in spsc_pop
    atomic_store_explicit(&r->tail, next, memory_order_release); // from now on the consumer can see it
    return 0; // pushed
}

// Second thread only. Returns 0 when popped, -1 if the ring is empty.
// Copies the message out first, then moves the head. Otherwise, the producer
// could overwrite the message while its still getting copied.
int spsc_pop(struct spsc_ring *r, struct md_msg *out) {
    size_t head = atomic_load_explicit(&r->head, memory_order_relaxed); // read
    size_t tail = atomic_load_explicit(&r->tail, memory_order_acquire); // acquire: if we see the new tail, we also see the whole message
    if (head == tail) return -1; // nothing to read, so ring is empty
    *out = r->slots[head]; // copy it out while the slot is still ours
    // Release: the slot is free again, pairs with the acquire in spsc_push
    atomic_store_explicit(&r->head, (head + 1) & (SPSC_CAPACITY - 1), // move to the next slot, wraps like in push
                          memory_order_release); // the producer may now reuse the slot
    return 0; // got one
}

// Only the tests use this for getting the size of the ring, which is caluclted as a snapshot from the head and tail
size_t spsc_size(const struct spsc_ring *r) {
    size_t head = atomic_load_explicit(&r->head, memory_order_acquire); // two separate reads, so it can already be outdated
    size_t tail = atomic_load_explicit(&r->tail, memory_order_acquire); // the other thread may have moved in between
    return (tail - head) & (SPSC_CAPACITY - 1); // the & handles wrap-around: head 1020, tail 4 = 8 messages
}
