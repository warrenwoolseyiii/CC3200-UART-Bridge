#include <stdio.h>
#include "ringbuf.h"

#define SIZE 16

static int failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        failures++; \
    } \
} while (0)

int main(void)
{
    uint8_t storage[SIZE];
    ringbuf_t rb;
    uint8_t val;

    /* init: empty */
    ringbuf_init(&rb, storage, SIZE);
    CHECK(ringbuf_count(&rb) == 0);
    CHECK(ringbuf_free(&rb) == SIZE);

    /* put/get order */
    CHECK(ringbuf_put(&rb, 1) == true);
    CHECK(ringbuf_put(&rb, 2) == true);
    CHECK(ringbuf_put(&rb, 3) == true);
    CHECK(ringbuf_count(&rb) == 3);
    CHECK(ringbuf_get(&rb, &val) == true && val == 1);
    CHECK(ringbuf_get(&rb, &val) == true && val == 2);
    CHECK(ringbuf_get(&rb, &val) == true && val == 3);
    CHECK(ringbuf_count(&rb) == 0);

    /* full */
    for (int i = 0; i < SIZE; i++)
        CHECK(ringbuf_put(&rb, (uint8_t)i) == true);
    CHECK(ringbuf_count(&rb) == SIZE);
    CHECK(ringbuf_free(&rb) == 0);
    CHECK(ringbuf_put(&rb, 0xFF) == false);

    /* empty get after draining */
    for (int i = 0; i < SIZE; i++)
        CHECK(ringbuf_get(&rb, &val) == true);
    CHECK(ringbuf_count(&rb) == 0);
    CHECK(ringbuf_get(&rb, &val) == false);

    /* wrap-around: fill and drain many times past the index mask */
    for (int round = 0; round < 10; round++) {
        for (int i = 0; i < SIZE; i++)
            CHECK(ringbuf_put(&rb, (uint8_t)i) == true);
        for (int i = 0; i < SIZE; i++) {
            CHECK(ringbuf_get(&rb, &val) == true);
            CHECK(val == (uint8_t)i);
        }
        CHECK(ringbuf_count(&rb) == 0);
    }

    /* interleaved put/get */
    for (int i = 0; i < 100; i++) {
        CHECK(ringbuf_put(&rb, (uint8_t)i) == true);
        CHECK(ringbuf_get(&rb, &val) == true);
        CHECK(val == (uint8_t)i);
    }
    CHECK(ringbuf_count(&rb) == 0);

    /* peek: copies without consuming, bounded by max and count */
    ringbuf_init(&rb, storage, SIZE);
    CHECK(ringbuf_peek(&rb, &val, 1) == 0);
    for (int i = 0; i < 5; i++)
        CHECK(ringbuf_put(&rb, (uint8_t)(10 + i)) == true);
    uint8_t pbuf[8];
    CHECK(ringbuf_peek(&rb, pbuf, 3) == 3);
    CHECK(pbuf[0] == 10 && pbuf[1] == 11 && pbuf[2] == 12);
    CHECK(ringbuf_count(&rb) == 5);
    CHECK(ringbuf_peek(&rb, pbuf, 8) == 5);
    CHECK(pbuf[4] == 14);
    CHECK(ringbuf_count(&rb) == 5);

    /* skip: consumes up to n, returns actual count */
    CHECK(ringbuf_skip(&rb, 2) == 2);
    CHECK(ringbuf_count(&rb) == 3);
    CHECK(ringbuf_get(&rb, &val) == true && val == 12);
    CHECK(ringbuf_skip(&rb, 100) == 2);
    CHECK(ringbuf_count(&rb) == 0);
    CHECK(ringbuf_skip(&rb, 1) == 0);

    /* peek/skip across wraparound */
    ringbuf_init(&rb, storage, SIZE);
    for (int i = 0; i < 12; i++)
        CHECK(ringbuf_put(&rb, (uint8_t)i) == true);
    CHECK(ringbuf_skip(&rb, 10) == 10);
    for (int i = 0; i < 10; i++)
        CHECK(ringbuf_put(&rb, (uint8_t)(100 + i)) == true);
    CHECK(ringbuf_count(&rb) == 12);
    CHECK(ringbuf_peek(&rb, pbuf, 8) == 8);
    CHECK(pbuf[0] == 10 && pbuf[1] == 11 && pbuf[2] == 100 && pbuf[7] == 105);
    CHECK(ringbuf_skip(&rb, 8) == 8);
    CHECK(ringbuf_peek(&rb, pbuf, 8) == 4);
    CHECK(pbuf[0] == 106 && pbuf[3] == 109);

    if (failures == 0) {
        printf("PASS: all ringbuf tests passed\n");
        return 0;
    }
    fprintf(stderr, "FAIL: %d assertion(s) failed\n", failures);
    return 1;
}
