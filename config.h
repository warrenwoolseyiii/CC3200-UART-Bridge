#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>

typedef enum {
    UART_PARITY_NONE = 0,
    UART_PARITY_EVEN,
    UART_PARITY_ODD
} uart_parity_t;

/* data_bits: 5..8, stop_bits: 1 or 2 */
typedef struct {
    uint32_t      baud;
    uint8_t       data_bits;
    uart_parity_t parity;
    uint8_t       stop_bits;
} uart_cfg_t;

#define CONFIG_BAUD_MIN 300u
#define CONFIG_BAUD_MAX 3000000u

/* Host port is fixed at 115200 8N1 (the FTDI virtual port ignores the PC baud). */
#define CONFIG_HOST_UART   { 115200u, 8u, UART_PARITY_NONE, 1u }
#define CONFIG_TARGET_UART { 115200u, 8u, UART_PARITY_NONE, 1u }

#endif
