#ifndef CONFIG_CODEC_H
#define CONFIG_CODEC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "config.h"

/* Serialized record: magic(4) version(1) data_bits(1) parity(1) stop_bits(1) baud(4) crc(4), little-endian. */
#define CONFIG_CODEC_SIZE    16u
#define CONFIG_CODEC_VERSION 1u

typedef enum {
    CONFIG_CODEC_OK = 0,
    CONFIG_CODEC_ERR_TRUNCATED,
    CONFIG_CODEC_ERR_MAGIC,
    CONFIG_CODEC_ERR_VERSION,
    CONFIG_CODEC_ERR_CRC,
    CONFIG_CODEC_ERR_FIELD
} config_codec_err_t;

uint32_t config_crc32(const uint8_t *buf, size_t len);
bool config_codec_valid(const uart_cfg_t *cfg);
void config_codec_encode(const uart_cfg_t *cfg, uint8_t out[CONFIG_CODEC_SIZE]);
config_codec_err_t config_codec_decode(const uint8_t *buf, size_t len, uart_cfg_t *out);

#endif
