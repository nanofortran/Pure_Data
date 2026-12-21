#include "ring.h"
#include <stdlib.h>
#include <stdio.h>
#include <assert.h>
#include <pthread.h>
#include <sched.h>

#define FRAMES 300000u
static ic_ring q;
static void *producer(void *arg)
{
    (void)arg;
    for (uint32_t n = 0; n < FRAMES;) {
        uint32_t h = atomic_load_explicit(&q.head, memory_order_relaxed);
        uint32_t t = atomic_load_explicit(&q.tail, memory_order_acquire);
        uint32_t free_count = IC_RING_CAPACITY - (h - t);
        uint32_t count = FRAMES - n;
        if (count > 127) count = 127;
        if (count > free_count) count = free_count;
        if (!count) { sched_yield(); continue; }
        for (uint32_t i = 0; i < count; ++i) {
            q.pcm[(h + i) & IC_RING_MASK][0] = (float)(n + i);
            q.pcm[(h + i) & IC_RING_MASK][1] = -(float)(n + i);
        }
        atomic_store_explicit(&q.head, h + count, memory_order_release);
        n += count;
    }
    return NULL;
}
int main(void)
{
    ic_ring_init(&q);
    /* Also exercise the uint32_t index wrap. */
    atomic_store(&q.head, UINT32_MAX - 128);
    atomic_store(&q.tail, UINT32_MAX - 128);
    pthread_t t;
    if (pthread_create(&t, NULL, producer, NULL)) return 1;
    float l[113], r[113];
    for (uint32_t n = 0; n < FRAMES;) {
        uint32_t count = ic_ring_read(&q, l, r, 113);
        if (!count) { sched_yield(); continue; }
        for (uint32_t i = 0; i < count; ++i) {
            assert(l[i] == (float)(n + i));
            assert(r[i] == -(float)(n + i));
        }
        n += count;
    }
    pthread_join(t, NULL);
    assert(ic_ring_count(&q) == 0);
    puts("ring buffer concurrency and index wrap passed");
    return 0;
}
