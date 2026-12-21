#include "escape.h"

#define GUARD_MS   1000u
#define ESC_CHAR   '+'
#define ESC_COUNT  3u

enum {
    ST_IDLE,
    ST_PLUS,    /* 1..2 '+' held, gaps below GUARD_MS */
    ST_GUARD    /* 3 '+' held, waiting for trailing silence */
};

static int silent_for(const escape_t *e, uint32_t now_ms)
{
    return !e->has_last || (uint32_t)(now_ms - e->last_ms) >= GUARD_MS;
}

static size_t release_held(escape_t *e, uint8_t *out)
{
    size_t n = e->count;
    for (size_t i = 0; i < n; i++)
        out[i] = ESC_CHAR;
    e->count = 0;
    e->state = ST_IDLE;
    return n;
}

void escape_init(escape_t *e)
{
    e->state = ST_IDLE;
    e->count = 0;
    e->has_last = 0;
    e->last_ms = 0;
}

void escape_reset(escape_t *e, uint32_t now_ms)
{
    escape_init(e);
    e->has_last = 1;
    e->last_ms = now_ms;
}

size_t escape_feed(escape_t *e, uint8_t c, uint32_t now_ms, uint8_t *out, escape_event_t *ev)
{
    size_t n = 0;
    *ev = ESC_NONE;

    switch (e->state) {
    case ST_IDLE:
        if (c == ESC_CHAR && silent_for(e, now_ms)) {
            e->state = ST_PLUS;
            e->count = 1;
        } else {
            out[n++] = c;
        }
        break;

    case ST_PLUS:
        if (c == ESC_CHAR) {
            if (silent_for(e, now_ms)) {
                /* gap too long: the held '+' are plain data, this one starts over */
                n = release_held(e, out);
                e->state = ST_PLUS;
                e->count = 1;
            } else if (++e->count == ESC_COUNT) {
                e->state = ST_GUARD;
            }
        } else {
            n = release_held(e, out);
            out[n++] = c;
        }
        break;

    case ST_GUARD:
        if (silent_for(e, now_ms)) {
            e->state = ST_IDLE;
            e->count = 0;
            *ev = ESC_COMMAND;
        } else {
            n = release_held(e, out);
            out[n++] = c;
        }
        break;

    default:
        out[n++] = c;
        e->state = ST_IDLE;
        break;
    }

    e->has_last = 1;
    e->last_ms = now_ms;
    return n;
}

size_t escape_poll(escape_t *e, uint32_t now_ms, uint8_t *out, escape_event_t *ev)
{
    size_t n = 0;
    *ev = ESC_NONE;

    if (!silent_for(e, now_ms))
        return 0;

    if (e->state == ST_PLUS) {
        n = release_held(e, out);
    } else if (e->state == ST_GUARD) {
        e->state = ST_IDLE;
        e->count = 0;
        *ev = ESC_COMMAND;
    }
    return n;
}
