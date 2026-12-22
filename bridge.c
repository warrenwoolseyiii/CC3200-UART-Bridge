#include <string.h>
#include "bridge.h"
#include "command.h"
#include "escape.h"
#include "stats.h"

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
static escape_t s_esc;
static command_t s_cmd;
static int s_in_cmd;

void bridge_init(transport_t *host, transport_t *target, uart_cfg_t *target_cfg)
{
    s_host = host;
    s_target = target;
    s_h2t.len = 0;
    s_h2t.head = 0;
    s_t2h.len = 0;
    s_t2h.head = 0;
    escape_init(&s_esc);
    command_init(&s_cmd, host, target, target_cfg);
    s_in_cmd = 0;
}

void bridge_set_store(const config_store_t *store_ops)
{
    command_set_store(&s_cmd, store_ops);
}

static void stage_flush(transport_t *dst, stage_t *st, uint32_t *fwd)
{
    if (st->len == 0)
        return;
    size_t n = dst->write(dst->ctx, st->buf + st->head, st->len);
    st->head += n;
    st->len -= n;
    *fwd += (uint32_t)n;
    if (st->len == 0)
        st->head = 0;
}

/* Makes room for n bytes at the tail. Returns 0 if the stage cannot hold them. */
static int stage_reserve(stage_t *st, size_t n)
{
    if (st->head + st->len + n > STAGE_SIZE) {
        memmove(st->buf, st->buf + st->head, st->len);
        st->head = 0;
    }
    return st->len + n <= STAGE_SIZE;
}

static void stage_append(stage_t *st, const uint8_t *b, size_t n)
{
    memcpy(st->buf + st->head + st->len, b, n);
    st->len += n;
}

static void cmd_byte(uint8_t c, uint32_t now_ms)
{
    if (command_feed(&s_cmd, c)) {
        s_in_cmd = 0;
        escape_reset(&s_esc, now_ms);
    }
}

static void enter_cmd(void)
{
    s_in_cmd = 1;
    command_enter(&s_cmd);
}

static void poll_inner(uint32_t now_ms)
{
    uint8_t c;
    uint8_t out[ESCAPE_MAX_OUT];
    escape_event_t ev;
    size_t n;

    if (!s_host || !s_target)
        return;

    if (s_in_cmd) {
        while (s_in_cmd && s_host->read(s_host->ctx, &c, 1) == 1)
            cmd_byte(c, now_ms);
        return;
    }

    if (stage_reserve(&s_h2t, ESCAPE_MAX_OUT)) {
        n = escape_poll(&s_esc, now_ms, out, &ev);
        stage_append(&s_h2t, out, n);
        if (ev == ESC_COMMAND) {
            enter_cmd();
            return;
        }

        while (stage_reserve(&s_h2t, ESCAPE_MAX_OUT) && s_host->read(s_host->ctx, &c, 1) == 1) {
            n = escape_feed(&s_esc, c, now_ms, out, &ev);
            stage_append(&s_h2t, out, n);
            if (ev == ESC_COMMAND) {
                enter_cmd();
                cmd_byte(c, now_ms);
                break;
            }
        }
    }

    if (s_in_cmd)
        return;

    stage_flush(s_target, &s_h2t, &g_bridge_stats.h2t_fwd);

    if (s_t2h.len == 0) {
        s_t2h.head = 0;
        s_t2h.len = s_target->read(s_target->ctx, s_t2h.buf, STAGE_SIZE);
    }
    stage_flush(s_host, &s_t2h, &g_bridge_stats.t2h_fwd);
}

void bridge_poll(uint32_t now_ms)
{
    poll_inner(now_ms);
    g_bridge_stats.h2t_pending = (uint32_t)s_h2t.len;
    g_bridge_stats.t2h_pending = (uint32_t)s_t2h.len;
}
