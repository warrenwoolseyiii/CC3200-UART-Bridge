#include <stdio.h>
#include <string.h>
#include "escape.h"

typedef struct {
    uint8_t out[256];
    size_t  n;
    int     cmds;
} sink_t;

static int failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        failures++; \
    } \
} while (0)

static void setup(sink_t *s, escape_t *e)
{
    memset(s, 0, sizeof(*s));
    escape_init(e);
}

static void add(sink_t *s, const uint8_t *b, size_t n)
{
    memcpy(s->out + s->n, b, n);
    s->n += n;
}

static void feed(sink_t *s, escape_t *e, uint8_t c, uint32_t t)
{
    uint8_t out[ESCAPE_MAX_OUT];
    escape_event_t ev;
    size_t n = escape_feed(e, c, t, out, &ev);
    add(s, out, n);
    if (ev == ESC_COMMAND)
        s->cmds++;
}

static void tick(sink_t *s, escape_t *e, uint32_t t)
{
    uint8_t out[ESCAPE_MAX_OUT];
    escape_event_t ev;
    size_t n = escape_poll(e, t, out, &ev);
    add(s, out, n);
    if (ev == ESC_COMMAND)
        s->cmds++;
}

static int out_is(const sink_t *s, const char *expect)
{
    size_t n = strlen(expect);
    return s->n == n && memcmp(s->out, expect, n) == 0;
}

int main(void)
{
    sink_t s;
    escape_t e;

    /* valid guard: silence, +++, silence -> command */
    setup(&s, &e);
    feed(&s, &e, 'x', 0);
    feed(&s, &e, '+', 2000);
    feed(&s, &e, '+', 2300);
    feed(&s, &e, '+', 2600);
    CHECK(s.cmds == 0);
    tick(&s, &e, 3599);
    CHECK(s.cmds == 0);
    tick(&s, &e, 3600);
    CHECK(s.cmds == 1);
    CHECK(out_is(&s, "x"));

    /* same guard, completed by the next byte instead of poll */
    setup(&s, &e);
    feed(&s, &e, '+', 2000);
    feed(&s, &e, '+', 2100);
    feed(&s, &e, '+', 2200);
    feed(&s, &e, 'c', 3300);
    CHECK(s.cmds == 1);
    CHECK(out_is(&s, ""));

    /* no silence before the first '+': all forwarded */
    setup(&s, &e);
    feed(&s, &e, 'a', 0);
    feed(&s, &e, '+', 500);
    feed(&s, &e, '+', 800);
    feed(&s, &e, '+', 1100);
    tick(&s, &e, 2100);
    CHECK(s.cmds == 0);
    CHECK(out_is(&s, "a+++"));

    /* gap of 1000 ms or more between pluses: the held '+' are released */
    setup(&s, &e);
    feed(&s, &e, '+', 2000);
    feed(&s, &e, '+', 3100);
    feed(&s, &e, '+', 3400);
    feed(&s, &e, '+', 3700);
    tick(&s, &e, 4699);
    CHECK(s.cmds == 0);
    tick(&s, &e, 4700);
    CHECK(s.cmds == 1);
    CHECK(out_is(&s, "+"));

    /* trailing silence too short, then a data byte: released */
    setup(&s, &e);
    feed(&s, &e, '+', 2000);
    feed(&s, &e, '+', 2300);
    feed(&s, &e, '+', 2600);
    feed(&s, &e, 'z', 3000);
    CHECK(s.cmds == 0);
    CHECK(out_is(&s, "+++z"));

    /* trailing silence too short, then another '+': all four released */
    setup(&s, &e);
    feed(&s, &e, '+', 2000);
    feed(&s, &e, '+', 2300);
    feed(&s, &e, '+', 2600);
    feed(&s, &e, '+', 3000);
    CHECK(s.cmds == 0);
    CHECK(out_is(&s, "++++"));

    /* poll releases held '+' once the sequence is broken by silence */
    setup(&s, &e);
    feed(&s, &e, '+', 2000);
    tick(&s, &e, 2999);
    CHECK(out_is(&s, ""));
    tick(&s, &e, 3000);
    CHECK(out_is(&s, "+"));
    feed(&s, &e, 'q', 3200);
    CHECK(out_is(&s, "+q"));
    CHECK(s.cmds == 0);

    /* a data byte during the trailing wait is not a command */
    setup(&s, &e);
    feed(&s, &e, '+', 2000);
    feed(&s, &e, '+', 2300);
    feed(&s, &e, '+', 2600);
    tick(&s, &e, 3500);
    CHECK(s.cmds == 0);
    feed(&s, &e, 'k', 3500);
    CHECK(out_is(&s, "+++k"));

    /* fast binary '+' run with no guard times: passes through unchanged */
    setup(&s, &e);
    for (uint32_t i = 0; i < 6; i++)
        feed(&s, &e, '+', 5000 + 10 * i);
    CHECK(s.cmds == 0);
    CHECK(out_is(&s, "++++++"));

    /* a single '+' after a long silence is held until broken */
    setup(&s, &e);
    feed(&s, &e, '+', 5000);
    feed(&s, &e, 'b', 5010);
    CHECK(out_is(&s, "+b"));

    if (failures == 0) {
        printf("PASS: all escape tests passed\n");
        return 0;
    }
    fprintf(stderr, "FAIL: %d assertion(s) failed\n", failures);
    return 1;
}
