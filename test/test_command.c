#include <stdio.h>
#include <string.h>
#include "command.h"
#include "stats.h"

#define FAKE_BUF_SIZE 1024

typedef struct {
    uint8_t      tx[FAKE_BUF_SIZE + 1];
    size_t       tx_len;
    uart_cfg_t   last;
    int          configured;
    int          reject;
} fake_t;

typedef struct {
    int         save_calls;
    int         save_result;
    uart_cfg_t  saved;
    int         erase_calls;
    int         erase_result;
    int         exists_result;
} store_t;

static store_t *g_store_ctx;

static size_t fake_read(void *ctx, uint8_t *buf, size_t max)
{
    (void)ctx;
    (void)buf;
    (void)max;
    return 0;
}

static size_t fake_write(void *ctx, const uint8_t *buf, size_t len)
{
    fake_t *f = (fake_t *)ctx;
    size_t room = FAKE_BUF_SIZE - f->tx_len;
    size_t n = len < room ? len : room;
    memcpy(f->tx + f->tx_len, buf, n);
    f->tx_len += n;
    f->tx[f->tx_len] = '\0';
    return n;
}

static size_t fake_available(void *ctx)
{
    (void)ctx;
    return 0;
}

static int fake_configure(void *ctx, const uart_cfg_t *cfg)
{
    fake_t *f = (fake_t *)ctx;
    if (f->reject)
        return -1;
    f->last = *cfg;
    f->configured++;
    return 0;
}

static void make_fake(transport_t *t, fake_t *f)
{
    memset(f, 0, sizeof(*f));
    t->read = fake_read;
    t->write = fake_write;
    t->available = fake_available;
    t->configure = fake_configure;
    t->ctx = f;
}

static int fake_save(const uart_cfg_t *cfg)
{
    g_store_ctx->save_calls++;
    g_store_ctx->saved = *cfg;
    return g_store_ctx->save_result;
}

static int fake_erase(void)
{
    g_store_ctx->erase_calls++;
    return g_store_ctx->erase_result;
}

static bool fake_exists(void)
{
    return g_store_ctx->exists_result != 0;
}

static void make_store(config_store_t *s, store_t *st)
{
    memset(st, 0, sizeof(*st));
    g_store_ctx = st;
    s->save = fake_save;
    s->erase = fake_erase;
    s->exists = fake_exists;
}

static int failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        failures++; \
    } \
} while (0)

static void type(command_t *c, const char *s)
{
    for (; *s; s++)
        (void)command_feed(c, (uint8_t)*s);
}

static int out_has(const fake_t *f, const char *s)
{
    return strstr((const char *)f->tx, s) != NULL;
}

static void clear_out(fake_t *f)
{
    f->tx_len = 0;
    f->tx[0] = '\0';
}

int main(void)
{
    static const uart_cfg_t base = CONFIG_TARGET_UART;
    uart_cfg_t cfg;
    transport_t host_t, target_t;
    fake_t host, target;
    command_t c;

    /* B: valid values apply and reach the target transport */
    make_fake(&host_t, &host);
    make_fake(&target_t, &target);
    cfg = base;
    command_init(&c, &host_t, &target_t, &cfg);

    type(&c, "B 9600\r");
    CHECK(cfg.baud == 9600);
    CHECK(target.configured == 1);
    CHECK(target.last.baud == 9600);
    CHECK(out_has(&host, "OK\r\n"));

    type(&c, "B 300\r");
    CHECK(cfg.baud == 300);
    type(&c, "B 3000000\r");
    CHECK(cfg.baud == 3000000u);

    /* B: invalid values are rejected and leave the config unchanged */
    const char *bad_baud[] = {
        "B 299\r", "B 3000001\r", "B 0\r", "B abc\r", "B\r",
        "B 9600x\r", "B -1\r", "B 99999999999999\r"
    };
    for (size_t i = 0; i < sizeof(bad_baud) / sizeof(bad_baud[0]); i++) {
        cfg = base;
        clear_out(&host);
        type(&c, bad_baud[i]);
        CHECK(cfg.baud == base.baud);
        CHECK(out_has(&host, "ERR"));
    }

    /* B: target rejecting the config keeps the old value */
    cfg = base;
    target.reject = 1;
    clear_out(&host);
    type(&c, "B 9600\r");
    CHECK(cfg.baud == base.baud);
    CHECK(out_has(&host, "ERR"));
    target.reject = 0;

    /* F: valid formats */
    cfg = base;
    type(&c, "F 7E1\r");
    CHECK(cfg.data_bits == 7);
    CHECK(cfg.parity == UART_PARITY_EVEN);
    CHECK(cfg.stop_bits == 1);

    type(&c, "F 8N2\r");
    CHECK(cfg.data_bits == 8);
    CHECK(cfg.parity == UART_PARITY_NONE);
    CHECK(cfg.stop_bits == 2);

    type(&c, "F 8o1\r");
    CHECK(cfg.parity == UART_PARITY_ODD);
    CHECK(cfg.data_bits == 8);

    type(&c, "F 5e2\r");
    CHECK(cfg.data_bits == 5);
    CHECK(cfg.parity == UART_PARITY_EVEN);
    CHECK(cfg.stop_bits == 2);

    /* F: invalid formats are rejected and leave the config unchanged */
    const char *bad_fmt[] = {
        "F 9N1\r", "F 4N1\r", "F 8X1\r", "F 8N3\r", "F 8N\r",
        "F 8N1x\r", "F 8\r", "F\r", "F 81N\r"
    };
    for (size_t i = 0; i < sizeof(bad_fmt) / sizeof(bad_fmt[0]); i++) {
        cfg = base;
        clear_out(&host);
        type(&c, bad_fmt[i]);
        CHECK(cfg.data_bits == base.data_bits);
        CHECK(cfg.parity == base.parity);
        CHECK(cfg.stop_bits == base.stop_bits);
        CHECK(out_has(&host, "ERR"));
    }

    /* CR LF: one line, one command */
    cfg = base;
    target.configured = 0;
    type(&c, "B 1200\r\n");
    CHECK(target.configured == 1);
    CHECK(cfg.baud == 1200);

    /* backspace edits the line before it is parsed */
    cfg = base;
    type(&c, "B 96\b00\r");
    CHECK(cfg.baud == 900);

    /* overlong line is reported, not parsed */
    cfg = base;
    clear_out(&host);
    for (int i = 0; i < 40; i++)
        (void)command_feed(&c, 'A');
    type(&c, "\r");
    CHECK(out_has(&host, "ERR"));
    CHECK(cfg.baud == base.baud);

    /* S, C, ?, unknown with no store attached */
    clear_out(&host);
    type(&c, "S\r");
    CHECK(out_has(&host, "cfg 115200 8N1"));
    CHECK(out_has(&host, "host rx="));
    CHECK(out_has(&host, "target rx="));
    CHECK(out_has(&host, "bridge h2t="));
    CHECK(out_has(&host, " t2h_pend="));
    CHECK(out_has(&host, "overrun="));
    CHECK(out_has(&host, "break="));
    CHECK(!out_has(&host, "saved "));

    clear_out(&host);
    type(&c, "C\r");
    CHECK(g_port_stats[0].rx_bytes == 0);
    CHECK(out_has(&host, "OK"));

    clear_out(&host);
    type(&c, "W\r");
    CHECK(out_has(&host, "ERR no config store"));
    clear_out(&host);
    type(&c, "R\r");
    CHECK(out_has(&host, "ERR no config store"));

    clear_out(&host);
    type(&c, "?\r");
    CHECK(out_has(&host, "B <baud>"));
    CHECK(out_has(&host, "W "));
    CHECK(out_has(&host, "R "));

    clear_out(&host);
    type(&c, "Q\r");
    CHECK(out_has(&host, "ERR"));

    /* W, R, S with a fake store */
    {
        store_t st;
        config_store_t store;
        make_store(&store, &st);
        command_set_store(&c, &store);
        cfg = base;

        /* W: saves the live config and reports OK */
        type(&c, "B 19200\r");
        clear_out(&host);
        type(&c, "W\r");
        CHECK(st.save_calls == 1);
        CHECK(st.saved.baud == 19200);
        CHECK(out_has(&host, "OK\r\n"));

        /* W: a store failure is reported with its code */
        st.save_result = -4;
        clear_out(&host);
        type(&c, "W\r");
        CHECK(out_has(&host, "ERR save -4"));
        st.save_result = 0;

        /* S: reports saved state */
        st.exists_result = 1;
        clear_out(&host);
        type(&c, "S\r");
        CHECK(out_has(&host, "saved yes"));
        st.exists_result = 0;
        clear_out(&host);
        type(&c, "S\r");
        CHECK(out_has(&host, "saved no"));

        /* R: restores defaults on the target and erases the file */
        type(&c, "B 9600\r");
        target.configured = 0;
        clear_out(&host);
        type(&c, "R\r");
        CHECK(cfg.baud == base.baud);
        CHECK(target.last.baud == base.baud);
        CHECK(st.erase_calls == 1);
        CHECK(out_has(&host, "OK\r\n"));

        /* R: target rejection keeps the file and live config */
        type(&c, "B 9600\r");
        target.reject = 1;
        clear_out(&host);
        type(&c, "R\r");
        CHECK(cfg.baud == 9600);
        CHECK(st.erase_calls == 1);
        CHECK(out_has(&host, "ERR target rejected config"));
        target.reject = 0;

        /* R: erase failure is reported */
        st.erase_result = -1;
        clear_out(&host);
        type(&c, "R\r");
        CHECK(out_has(&host, "ERR erase -1"));
        st.erase_result = 0;

        command_set_store(&c, NULL);
    }

    /* prompt and banner */
    clear_out(&host);
    command_enter(&c);
    CHECK(out_has(&host, "\r\nOK\r\n> "));

    /* X returns true only on the line end */
    {
        bool exit_seen = false;
        const char *x = "X\r";
        for (const char *p = x; *p; p++)
            exit_seen = command_feed(&c, (uint8_t)*p) || exit_seen;
        CHECK(exit_seen);
    }

    if (failures == 0) {
        printf("PASS: all command tests passed\n");
        return 0;
    }
    fprintf(stderr, "FAIL: %d assertion(s) failed\n", failures);
    return 1;
}
