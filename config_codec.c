#include <string.h>
#include "config_codec.h"

#define CONFIG_CODEC_MAGIC 0x31475342u  /* "BSG1" */

#define OFF_MAGIC   0u
#define OFF_VERSION 4u
#define OFF_DATA    5u
#define OFF_PARITY  6u
#define OFF_STOP    7u
#define OFF_BAUD    8u
#define OFF_CRC     12u
#define CRC_COVERED OFF_CRC

static void put_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v);
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static uint32_t get_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

uint32_t config_crc32(const uint8_t *buf, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= buf[i];
        for (int k = 0; k < 8; k++)
            crc = (crc & 1u) ? (crc >> 1) ^ 0xEDB88320u : (crc >> 1);
    }
    return ~crc;
}

bool config_codec_valid(const uart_cfg_t *cfg)
{
    if (cfg->baud < CONFIG_BAUD_MIN || cfg->baud > CONFIG_BAUD_MAX)
        return false;
    if (cfg->data_bits < 5u || cfg->data_bits > 8u)
        return false;
    if (cfg->parity > UART_PARITY_ODD)
        return false;
    if (cfg->stop_bits < 1u || cfg->stop_bits > 2u)
        return false;
    return true;
}

void config_codec_encode(const uart_cfg_t *cfg, uint8_t out[CONFIG_CODEC_SIZE])
{
    put_le32(out + OFF_MAGIC, CONFIG_CODEC_MAGIC);
    out[OFF_VERSION] = CONFIG_CODEC_VERSION;
    out[OFF_DATA] = cfg->data_bits;
    out[OFF_PARITY] = (uint8_t)cfg->parity;
    out[OFF_STOP] = cfg->stop_bits;
    put_le32(out + OFF_BAUD, cfg->baud);
    put_le32(out + OFF_CRC, config_crc32(out, CRC_COVERED));
}

config_codec_err_t config_codec_decode(const uint8_t *buf, size_t len, uart_cfg_t *out)
{
    uart_cfg_t cfg;

    if (buf == NULL || len < CONFIG_CODEC_SIZE)
        return CONFIG_CODEC_ERR_TRUNCATED;
    if (get_le32(buf + OFF_MAGIC) != CONFIG_CODEC_MAGIC)
        return CONFIG_CODEC_ERR_MAGIC;
    if (buf[OFF_VERSION] != CONFIG_CODEC_VERSION)
        return CONFIG_CODEC_ERR_VERSION;
    if (get_le32(buf + OFF_CRC) != config_crc32(buf, CRC_COVERED))
        return CONFIG_CODEC_ERR_CRC;

    cfg.data_bits = buf[OFF_DATA];
    cfg.parity = (uart_parity_t)buf[OFF_PARITY];
    cfg.stop_bits = buf[OFF_STOP];
    cfg.baud = get_le32(buf + OFF_BAUD);
    if (!config_codec_valid(&cfg))
        return CONFIG_CODEC_ERR_FIELD;

    *out = cfg;
    return CONFIG_CODEC_OK;
}
