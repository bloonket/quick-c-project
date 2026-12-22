// Make sure asserts are always on, they are the tests
#undef NDEBUG
#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include "spsc_ring.h"

#define STRESS_MSGS 1000000u

static struct spsc_ring g_ring;

// Makes a test message. The price depends on seq, so we can spot a half-written message
static struct md_msg mk(uint32_t seq) {
    struct md_msg m = {0};
    m.magic = MSG_MAGIC;
    m.seq = seq;
    m.type = MSG_ADD;
    m.price = (int64_t)seq * 3;
    m.qty = 1;
    return m;
}

static int push_seq(struct spsc_ring *r, uint32_t seq) {
    struct md_msg m = mk(seq);
    return spsc_push(r, &m);
}

// Test 1: the basic rules of the ring, with one thread
static void test_single_thread(void) {
    struct spsc_ring *r = &g_ring;
    struct md_msg out;
    spsc_init(r);
    // A new ring is empty, and popping from it fails
    assert(spsc_size(r) == 0);
    assert(spsc_pop(r, &out) == -1);

    // It holds exactly 1023 messages, and one more is refused
    for (uint32_t i = 0; i < SPSC_CAPACITY - 1; i++) assert(push_seq(r, i) == 0);
    assert(spsc_size(r) == SPSC_CAPACITY - 1);
    assert(push_seq(r, 9999) == -1);

    // Pop half and refill, so the ring wraps around. Messages must still come out in order
    uint32_t half = (SPSC_CAPACITY - 1) / 2;
    for (uint32_t i = 0; i < half; i++) {
        assert(spsc_pop(r, &out) == 0);
        assert(out.seq == i);
    }
    for (uint32_t i = 0; i < half; i++)
        assert(push_seq(r, SPSC_CAPACITY - 1 + i) == 0);
    for (uint32_t i = half; i < SPSC_CAPACITY - 1 + half; i++) {
        assert(spsc_pop(r, &out) == 0);
        assert(out.seq == i);
    }
    assert(spsc_size(r) == 0);
}

// The second thread in test 2: pushes 1 million messages, retries when the ring is full
static void *producer(void *arg) {
    (void)arg;
    for (uint32_t i = 0; i < STRESS_MSGS; i++)
        while (push_seq(&g_ring, i) != 0) sched_yield();
    return NULL;
}


// Test 2: both threads at full speed. Every message must arrive once, in order and complete
static void test_two_threads(void) {
    spsc_init(&g_ring);
    pthread_t t;
    assert(pthread_create(&t, NULL, producer, NULL) == 0);
    for (uint32_t i = 0; i < STRESS_MSGS; i++) {
        struct md_msg out;
        while (spsc_pop(&g_ring, &out) != 0) sched_yield();
        assert(out.seq == i);
        assert(out.price == (int64_t)i * 3);
    }
    assert(pthread_join(t, NULL) == 0);
    assert(spsc_size(&g_ring) == 0);
}

int main(void) {
    test_single_thread();
    test_two_threads();
    printf("ring tests passed\n");
    return 0;
}
