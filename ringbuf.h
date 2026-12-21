#ifndef RINGBUF_H
#define RINGBUF_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef struct {
    uint8_t *buf;
    uint32_t mask;
    volatile uint32_t head;
    volatile uint32_t tail;
} ringbuf_t;

/* size must be a power of two */
void ringbuf_init(ringbuf_t *rb, uint8_t *storage, uint32_t size);
bool ringbuf_put(ringbuf_t *rb, uint8_t b);
bool ringbuf_get(ringbuf_t *rb, uint8_t *b);
uint32_t ringbuf_count(const ringbuf_t *rb);
uint32_t ringbuf_free(const ringbuf_t *rb);
/* Copies up to max bytes without consuming them; returns the count copied. */
uint32_t ringbuf_peek(const ringbuf_t *rb, uint8_t *buf, uint32_t max);
/* Consumes up to n bytes; returns the number actually consumed. */
uint32_t ringbuf_skip(ringbuf_t *rb, uint32_t n);

#endif
