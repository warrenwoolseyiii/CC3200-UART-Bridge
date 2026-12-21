#ifndef ESCAPE_H
#define ESCAPE_H

#include <stddef.h>
#include <stdint.h>

/* Largest number of bytes one call can return: 3 held '+' plus the current byte. */
#define ESCAPE_MAX_OUT 4u

typedef enum {
    ESC_NONE = 0,
    ESC_COMMAND     /* guard satisfied: enter command mode */
} escape_event_t;

typedef struct {
    uint8_t  state;
    uint8_t  count;      /* '+' bytes held back */
    uint8_t  has_last;   /* last_ms is valid */
    uint32_t last_ms;    /* time of the most recent byte */
} escape_t;

/* Silence before the first byte is assumed satisfied. */
void escape_init(escape_t *e);
/* Restart with a known last-byte time, so silence is measured from now_ms. */
void escape_reset(escape_t *e, uint32_t now_ms);

/*
 * Feeds one host byte. Writes forwardable bytes to out (at least
 * ESCAPE_MAX_OUT entries) and returns their count. When *ev is ESC_COMMAND
 * the byte c is consumed and must be passed to command input instead.
 */
size_t escape_feed(escape_t *e, uint8_t c, uint32_t now_ms, uint8_t *out, escape_event_t *ev);

/*
 * Call periodically without new input. Releases held '+' bytes once the
 * sequence is broken by silence, and reports ESC_COMMAND when the trailing
 * guard completes.
 */
size_t escape_poll(escape_t *e, uint32_t now_ms, uint8_t *out, escape_event_t *ev);

#endif
