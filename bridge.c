#include "bridge.h"

#define STAGE_SIZE 64

typedef struct {
    uint8_t buf[STAGE_SIZE];
    size_t  len;   /* bytes pending in buf */
    size_t  head;  /* index of next byte to write */
} stage_t;

static transport_t *s_host;
static transport_t *s_target;
static stage_t s_h2t;
static stage_t s_t2h;

void bridge_init(transport_t *host, transport_t *target)
{
    s_host = host;
    s_target = target;
    s_h2t.len = 0;
    s_h2t.head = 0;
    s_t2h.len = 0;
    s_t2h.head = 0;
}

static void pump(transport_t *src, transport_t *dst, stage_t *st)
{
    if (st->len == 0)
        st->len = src->read(src->ctx, st->buf, STAGE_SIZE);

    if (st->len > 0) {
        size_t n = dst->write(dst->ctx, st->buf + st->head, st->len);
        st->head += n;
        st->len -= n;
        if (st->len == 0)
            st->head = 0;
    }
}

void bridge_poll(void)
{
    if (!s_host || !s_target)
        return;
    pump(s_host, s_target, &s_h2t);
    pump(s_target, s_host, &s_t2h);
}
