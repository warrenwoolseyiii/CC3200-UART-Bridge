#include <stdio.h>
#include <string.h>
#include "bridge.h"

#define FAKE_BUF_SIZE 4096

typedef struct {
    uint8_t  rx[FAKE_BUF_SIZE];
    size_t   rx_len;
    uint8_t  tx[FAKE_BUF_SIZE];
    size_t   tx_len;
    size_t   accept_limit;  /* 0 = unlimited */
} fake_t;

static size_t fake_read(void *ctx, uint8_t *buf, size_t max)
{
    fake_t *f = (fake_t *)ctx;
    size_t n = f->rx_len < max ? f->rx_len : max;
    if (n > 0) {
        memcpy(buf, f->rx, n);
        memmove(f->rx, f->rx + n, f->rx_len - n);
        f->rx_len -= n;
    }
    return n;
}

static size_t fake_write(void *ctx, const uint8_t *buf, size_t len)
{
    fake_t *f = (fake_t *)ctx;
    size_t n = len;
    if (f->accept_limit != 0 && n > f->accept_limit)
        n = f->accept_limit;
    if (f->tx_len + n > FAKE_BUF_SIZE)
        n = FAKE_BUF_SIZE - f->tx_len;
    memcpy(f->tx + f->tx_len, buf, n);
    f->tx_len += n;
    return n;
}

static size_t fake_available(void *ctx)
{
    fake_t *f = (fake_t *)ctx;
    return f->rx_len;
}

static int fake_configure(void *ctx, const uart_cfg_t *cfg)
{
    (void)ctx;
    (void)cfg;
    return 0;
}

static void make_fake(transport_t *t, fake_t *f)
{
    t->read = fake_read;
    t->write = fake_write;
    t->available = fake_available;
    t->configure = fake_configure;
    t->ctx = f;
}

static int failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        failures++; \
    } \
} while (0)

int main(void)
{
    static const uart_cfg_t tcfg = CONFIG_TARGET_UART;
    uart_cfg_t cfg;

    /* host -> target */
    {
        fake_t hf, tf;
        transport_t ht, tt;
        memset(&hf, 0, sizeof(hf));
        memset(&tf, 0, sizeof(tf));
        make_fake(&ht, &hf);
        make_fake(&tt, &tf);
        cfg = tcfg;
        bridge_init(&ht, &tt, &cfg);

        const char msg[] = "hello";
        memcpy(hf.rx, msg, sizeof(msg) - 1);
        hf.rx_len = sizeof(msg) - 1;

        bridge_poll(0);

        CHECK(tf.tx_len == sizeof(msg) - 1);
        CHECK(memcmp(tf.tx, msg, sizeof(msg) - 1) == 0);
    }

    /* target -> host */
    {
        fake_t hf, tf;
        transport_t ht, tt;
        memset(&hf, 0, sizeof(hf));
        memset(&tf, 0, sizeof(tf));
        make_fake(&ht, &hf);
        make_fake(&tt, &tf);
        cfg = tcfg;
        bridge_init(&ht, &tt, &cfg);

        const char msg[] = "world";
        memcpy(tf.rx, msg, sizeof(msg) - 1);
        tf.rx_len = sizeof(msg) - 1;

        bridge_poll(0);

        CHECK(hf.tx_len == sizeof(msg) - 1);
        CHECK(memcmp(hf.tx, msg, sizeof(msg) - 1) == 0);
    }

    /* partial writes: destination accepts 1 byte per poll */
    {
        fake_t hf, tf;
        transport_t ht, tt;
        memset(&hf, 0, sizeof(hf));
        memset(&tf, 0, sizeof(tf));
        make_fake(&ht, &hf);
        make_fake(&tt, &tf);
        tf.accept_limit = 1;
        cfg = tcfg;
        bridge_init(&ht, &tt, &cfg);

        const size_t N = 100;
        for (size_t i = 0; i < N; i++)
            hf.rx[i] = (uint8_t)(i % 256);
        hf.rx_len = N;

        for (size_t i = 0; i < N; i++)
            bridge_poll(0);

        CHECK(tf.tx_len == N);
        for (size_t i = 0; i < N; i++)
            CHECK(tf.tx[i] == (uint8_t)(i % 256));
    }

    /* payload larger than staging buffer: no loss, no reordering */
    {
        fake_t hf, tf;
        transport_t ht, tt;
        memset(&hf, 0, sizeof(hf));
        memset(&tf, 0, sizeof(tf));
        make_fake(&ht, &hf);
        make_fake(&tt, &tf);
        tf.accept_limit = 10;
        cfg = tcfg;
        bridge_init(&ht, &tt, &cfg);

        const size_t N = 200;
        for (size_t i = 0; i < N; i++)
            hf.rx[i] = (uint8_t)(i * 7 + 3);
        hf.rx_len = N;

        size_t polls = 0;
        while (tf.tx_len < N && polls < 1000) {
            bridge_poll(0);
            polls++;
        }

        CHECK(tf.tx_len == N);
        for (size_t i = 0; i < N; i++)
            CHECK(tf.tx[i] == (uint8_t)(i * 7 + 3));
    }

    if (failures == 0) {
        printf("PASS: all bridge tests passed\n");
        return 0;
    }
    fprintf(stderr, "FAIL: %d assertion(s) failed\n", failures);
    return 1;
}
