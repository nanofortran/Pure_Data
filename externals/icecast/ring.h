#ifndef ICECAST_RING_H
#define ICECAST_RING_H
#include <stdatomic.h>
#include <stdint.h>
#include <stddef.h>

#define IC_RING_CAPACITY (1u << 16)
#define IC_RING_MASK (IC_RING_CAPACITY - 1u)

/* Single producer (Pd DSP), single consumer (stream worker).
 * Indices count frames, not samples; unsigned wrap is intentional.
 * Only the producer writes head; only the consumer writes tail. */
typedef struct {
    _Atomic uint32_t head, tail, dropped;
    float pcm[IC_RING_CAPACITY][2];
} ic_ring;

static inline void ic_ring_init(ic_ring *q)
{
    atomic_init(&q->head, 0);
    atomic_init(&q->tail, 0);
    atomic_init(&q->dropped, 0);
}
static inline uint32_t ic_ring_count(ic_ring *q)
{
    uint32_t tail = atomic_load_explicit(&q->tail, memory_order_acquire);
    uint32_t head = atomic_load_explicit(&q->head, memory_order_acquire);
    uint32_t n = head - tail;
    return n <= IC_RING_CAPACITY ? n : IC_RING_CAPACITY;
}
static inline void ic_ring_discard(ic_ring *q)
{
    atomic_store_explicit(&q->tail,
        atomic_load_explicit(&q->head, memory_order_acquire),
        memory_order_release);
}
static inline uint32_t ic_ring_read(ic_ring *q, float *left, float *right, uint32_t n)
{
    uint32_t t = atomic_load_explicit(&q->tail, memory_order_relaxed);
    uint32_t h = atomic_load_explicit(&q->head, memory_order_acquire);
    uint32_t ready = h - t;
    if (n > ready) n = ready;
    for (uint32_t i = 0; i < n; ++i) {
        left[i] = q->pcm[(t + i) & IC_RING_MASK][0];
        right[i] = q->pcm[(t + i) & IC_RING_MASK][1];
    }
    atomic_store_explicit(&q->tail, t + n, memory_order_release);
    return n;
}
#endif
