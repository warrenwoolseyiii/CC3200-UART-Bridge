#include <stdio.h>
#include <string.h>
#include "config_codec.h"

static int failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        failures++; \
    } \
} while (0)

static const uart_cfg_t sample = { 1200u, 7u, UART_PARITY_EVEN, 2u };

static void test_round_trip(void)
{
    uint8_t buf[CONFIG_CODEC_SIZE];
    uart_cfg_t out;

    memset(&out, 0, sizeof(out));
    config_codec_encode(&sample, buf);
    CHECK(config_codec_decode(buf, sizeof(buf), &out) == CONFIG_CODEC_OK);
    CHECK(out.baud == sample.baud);
    CHECK(out.data_bits == sample.data_bits);
    CHECK(out.parity == sample.parity);
    CHECK(out.stop_bits == sample.stop_bits);
}

static void test_crc_known_value(void)
{
    /* CRC-32 (IEEE) check value for "123456789" */
    CHECK(config_crc32((const uint8_t *)"123456789", 9) == 0xCBF43926u);
}

static void test_bad_magic(void)
{
    uint8_t buf[CONFIG_CODEC_SIZE];
    uart_cfg_t out;

    config_codec_encode(&sample, buf);
    buf[0] ^= 0xFFu;
    CHECK(config_codec_decode(buf, sizeof(buf), &out) == CONFIG_CODEC_ERR_MAGIC);
}

static void test_bad_version(void)
{
    uint8_t buf[CONFIG_CODEC_SIZE];
    uart_cfg_t out;

    config_codec_encode(&sample, buf);
    buf[4] = (uint8_t)(CONFIG_CODEC_VERSION + 1u);
    CHECK(config_codec_decode(buf, sizeof(buf), &out) == CONFIG_CODEC_ERR_VERSION);
}

static void test_bad_crc(void)
{
    uint8_t buf[CONFIG_CODEC_SIZE];
    uart_cfg_t out;

    config_codec_encode(&sample, buf);
    buf[8] ^= 0x01u;   /* flip a baud bit, leave the stored CRC */
    CHECK(config_codec_decode(buf, sizeof(buf), &out) == CONFIG_CODEC_ERR_CRC);

    config_codec_encode(&sample, buf);
    buf[CONFIG_CODEC_SIZE - 1] ^= 0x80u;
    CHECK(config_codec_decode(buf, sizeof(buf), &out) == CONFIG_CODEC_ERR_CRC);
}

static void test_truncated(void)
{
    uint8_t buf[CONFIG_CODEC_SIZE];
    uart_cfg_t out;

    config_codec_encode(&sample, buf);
    for (size_t len = 0; len < CONFIG_CODEC_SIZE; len++)
        CHECK(config_codec_decode(buf, len, &out) == CONFIG_CODEC_ERR_TRUNCATED);
    CHECK(config_codec_decode(NULL, CONFIG_CODEC_SIZE, &out) == CONFIG_CODEC_ERR_TRUNCATED);
}

/* Field validation runs on a record with a correct CRC so only the field check fails. */
static void expect_field_error(uart_cfg_t bad)
{
    uint8_t buf[CONFIG_CODEC_SIZE];
    uart_cfg_t out;

    config_codec_encode(&bad, buf);
    CHECK(config_codec_decode(buf, sizeof(buf), &out) == CONFIG_CODEC_ERR_FIELD);
}

static void test_invalid_fields(void)
{
    uart_cfg_t bad;

    bad = sample; bad.baud = 299u;         expect_field_error(bad);
    bad = sample; bad.baud = 3000001u;     expect_field_error(bad);
    bad = sample; bad.baud = 0u;           expect_field_error(bad);
    bad = sample; bad.data_bits = 4u;      expect_field_error(bad);
    bad = sample; bad.data_bits = 9u;      expect_field_error(bad);
    bad = sample; bad.stop_bits = 0u;      expect_field_error(bad);
    bad = sample; bad.stop_bits = 3u;      expect_field_error(bad);
    bad = sample; bad.parity = (uart_parity_t)3; expect_field_error(bad);
}

static void test_valid_bounds(void)
{
    uint8_t buf[CONFIG_CODEC_SIZE];
    uart_cfg_t out;
    uart_cfg_t edge = { 3000000u, 5u, UART_PARITY_NONE, 1u };

    config_codec_encode(&edge, buf);
    CHECK(config_codec_decode(buf, sizeof(buf), &out) == CONFIG_CODEC_OK);
    CHECK(out.baud == 3000000u);

    edge.baud = 300u;
    edge.data_bits = 8u;
    edge.stop_bits = 2u;
    config_codec_encode(&edge, buf);
    CHECK(config_codec_decode(buf, sizeof(buf), &out) == CONFIG_CODEC_OK);
}

int main(void)
{
    test_round_trip();
    test_crc_known_value();
    test_bad_magic();
    test_bad_version();
    test_bad_crc();
    test_truncated();
    test_invalid_fields();
    test_valid_bounds();

    if (failures == 0) {
        printf("PASS: all config codec tests passed\n");
        return 0;
    }
    fprintf(stderr, "FAIL: %d assertion(s) failed\n", failures);
    return 1;
}
