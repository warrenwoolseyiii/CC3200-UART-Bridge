#ifndef COMMAND_H
#define COMMAND_H

#include <stdbool.h>
#include <stdint.h>
#include "config.h"
#include "transport.h"

#define CMD_LINE_MAX 32u

/* Persistence hooks. Each returns 0 on success (save/erase) or a status code. */
typedef struct {
    int  (*save)(const uart_cfg_t *cfg);
    int  (*erase)(void);
    bool (*exists)(void);
} config_store_t;

typedef struct {
    transport_t *host;     /* console output and input */
    transport_t *target;   /* reconfigured by B, F and R */
    uart_cfg_t  *cfg;      /* live target config, updated on success */
    const config_store_t *store;  /* NULL disables W, R and the saved flag in S */
    char         line[CMD_LINE_MAX];
    uint8_t      len;
    bool         overflow;
    bool         skip_lf;  /* ignore the LF of a CR LF pair */
} command_t;

void command_init(command_t *c, transport_t *host, transport_t *target, uart_cfg_t *cfg);
void command_set_store(command_t *c, const config_store_t *store);
/* Prints the OK banner and prompt. */
void command_enter(command_t *c);
/* Consumes one host byte. Returns true when X was entered. */
bool command_feed(command_t *c, uint8_t ch);

#endif
