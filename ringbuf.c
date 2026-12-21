#include "ringbuf.h"

void ringbuf_init(ringbuf_t *rb, uint8_t *storage, uint32_t size)
{
    rb->buf = storage;
    rb->mask = size - 1;
    rb->head = 0;
    rb->tail = 0;
}

bool ringbuf_put(ringbuf_t *rb, uint8_t b)
{
    if (rb->head - rb->tail == rb->mask + 1)
        return false;
    rb->buf[rb->head & rb->mask] = b;
    rb->head = rb->head + 1;
    return true;
}

bool ringbuf_get(ringbuf_t *rb, uint8_t *b)
{
    if (rb->head == rb->tail)
        return false;
    *b = rb->buf[rb->tail & rb->mask];
    rb->tail = rb->tail + 1;
    return true;
}

uint32_t ringbuf_count(const ringbuf_t *rb)
{
    return rb->head - rb->tail;
}

uint32_t ringbuf_free(const ringbuf_t *rb)
{
    return (rb->mask + 1) - (rb->head - rb->tail);
}

uint32_t ringbuf_peek(const ringbuf_t *rb, uint8_t *buf, uint32_t max)
{
    uint32_t n = rb->head - rb->tail;
    if (n > max)
        n = max;
    for (uint32_t i = 0; i < n; i++)
        buf[i] = rb->buf[(rb->tail + i) & rb->mask];
    return n;
}

uint32_t ringbuf_skip(ringbuf_t *rb, uint32_t n)
{
    uint32_t avail = rb->head - rb->tail;
    if (n > avail)
        n = avail;
    rb->tail = rb->tail + n;
    return n;
}
