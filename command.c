#include <string.h>
#include "command.h"
#include "stats.h"

void command_set_store(command_t *c, const config_store_t *store)
{
    c->store = store;
}

#define BAUD_MIN 300u
#define BAUD_MAX 3000000u

/* Indexes into g_port_stats. */
#define STATS_HOST   0u
#define STATS_TARGET 1u

static void put(command_t *c, const char *s)
{
    const uint8_t *p = (const uint8_t *)s;
    size_t len = strlen(s);
    size_t off = 0;
    while (off < len)
        off += c->host->write(c->host->ctx, p + off, len - off);
}

static void put_uint(command_t *c, uint32_t v)
{
    char buf[11];
    size_t i = sizeof(buf) - 1;
    buf[i] = '\0';
    do {
        buf[--i] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v != 0);
    put(c, buf + i);
}

static char to_upper(char ch)
{
    return (ch >= 'a' && ch <= 'z') ? (char)(ch - 'a' + 'A') : ch;
}

static const char *skip_spaces(const char *s)
{
    while (*s == ' ')
        s++;
    return s;
}

static char parity_char(uart_parity_t p)
{
    switch (p) {
    case UART_PARITY_EVEN: return 'E';
    case UART_PARITY_ODD:  return 'O';
    default:               return 'N';
    }
}

static int parse_baud(const char *s, uint32_t *out)
{
    const char *start;
    uint32_t v = 0;

    s = skip_spaces(s);
    start = s;
    for (; *s >= '0' && *s <= '9'; s++) {
        v = v * 10u + (uint32_t)(*s - '0');
        if (v > BAUD_MAX)
            return -1;
    }
    if (s == start || *skip_spaces(s) != '\0')
        return -1;
    if (v < BAUD_MIN)
        return -1;
    *out = v;
    return 0;
}

/* Format: <5..8><N|E|O><1|2>, e.g. 8N1 or 7e2. */
static int parse_fmt(const char *s, uart_cfg_t *cfg)
{
    char d;
    char p;
    char st;

    s = skip_spaces(s);
    if (s[0] == '\0' || s[1] == '\0' || s[2] == '\0')
        return -1;
    if (s[3] != '\0' && s[3] != ' ')
        return -1;
    if (*skip_spaces(s + 3) != '\0')
        return -1;

    d = s[0];
    p = to_upper(s[1]);
    st = s[2];

    if (d < '5' || d > '8')
        return -1;
    switch (p) {
    case 'N': cfg->parity = UART_PARITY_NONE; break;
    case 'E': cfg->parity = UART_PARITY_EVEN; break;
    case 'O': cfg->parity = UART_PARITY_ODD;  break;
    default:  return -1;
    }
    if (st != '1' && st != '2')
        return -1;

    cfg->data_bits = (uint8_t)(d - '0');
    cfg->stop_bits = (uint8_t)(st - '0');
    return 0;
}

static void put_cfg(command_t *c)
{
    char par[2];
    par[0] = parity_char(c->cfg->parity);
    par[1] = '\0';

    put(c, "cfg ");
    put_uint(c, c->cfg->baud);
    put(c, " ");
    put_uint(c, c->cfg->data_bits);
    put(c, par);
    put_uint(c, c->cfg->stop_bits);
    put(c, "\r\n");
}

static void put_port(command_t *c, const char *name, const port_stats_t *s)
{
    put(c, name);
    put(c, " rx=");
    put_uint(c, s->rx_bytes);
    put(c, " tx=");
    put_uint(c, s->tx_bytes);
    put(c, " drop=");
    put_uint(c, s->rx_overflow);
    put(c, " overrun=");
    put_uint(c, s->rx_overrun);
    put(c, " framing=");
    put_uint(c, s->rx_framing);
    put(c, " parity=");
    put_uint(c, s->rx_parity);
    put(c, " break=");
    put_uint(c, s->rx_break);
    put(c, "\r\n");
}

static int apply_cfg(command_t *c, const uart_cfg_t *n)
{
    if (c->target->configure(c->target->ctx, n) != 0) {
        put(c, "ERR target rejected config\r\n");
        return -1;
    }
    *c->cfg = *n;
    put(c, "OK\r\n");
    return 0;
}

static void put_store_error(command_t *c, const char *what, int code)
{
    put(c, "ERR ");
    put(c, what);
    put(c, " ");
    if (code < 0) {
        put(c, "-");
        put_uint(c, (uint32_t)(-code));
    } else {
        put_uint(c, (uint32_t)code);
    }
    put(c, "\r\n");
}

static void cmd_save(command_t *c)
{
    int rc;

    if (c->store == NULL) {
        put(c, "ERR no config store\r\n");
        return;
    }
    rc = c->store->save(c->cfg);
    if (rc == 0)
        put(c, "OK\r\n");
    else
        put_store_error(c, "save", rc);
}

/* Restores defaults on the target first, then removes the saved file. */
static void cmd_restore(command_t *c)
{
    const uart_cfg_t defaults = CONFIG_TARGET_UART;
    int rc;

    if (c->store == NULL) {
        put(c, "ERR no config store\r\n");
        return;
    }
    if (c->target->configure(c->target->ctx, &defaults) != 0) {
        put(c, "ERR target rejected config\r\n");
        return;
    }
    *c->cfg = defaults;

    rc = c->store->erase();
    if (rc == 0)
        put(c, "OK\r\n");
    else
        put_store_error(c, "erase", rc);
}

/* Returns true for X. */
static bool exec_line(command_t *c)
{
    const char *p = c->line;
    uart_cfg_t n;
    char op;

    p = skip_spaces(p);
    op = to_upper(*p);
    if (op == '\0')
        return false;

    p++;
    if (*p != '\0' && *p != ' ') {
        put(c, "ERR unknown command, ? for help\r\n");
        return false;
    }

    switch (op) {
    case 'B': {
        uint32_t baud;
        if (parse_baud(p, &baud) != 0) {
            put(c, "ERR usage: B <300..3000000>\r\n");
            break;
        }
        n = *c->cfg;
        n.baud = baud;
        apply_cfg(c, &n);
        break;
    }
    case 'F':
        n = *c->cfg;
        if (parse_fmt(p, &n) != 0) {
            put(c, "ERR usage: F <5-8><N|E|O><1|2>, e.g. 8N1\r\n");
            break;
        }
        apply_cfg(c, &n);
        break;
    case 'S':
        put_cfg(c);
        put_port(c, "host", &g_port_stats[STATS_HOST]);
        put_port(c, "target", &g_port_stats[STATS_TARGET]);
        put(c, "bridge h2t=");
        put_uint(c, g_bridge_stats.h2t_fwd);
        put(c, " t2h=");
        put_uint(c, g_bridge_stats.t2h_fwd);
        put(c, " h2t_pend=");
        put_uint(c, g_bridge_stats.h2t_pending);
        put(c, " t2h_pend=");
        put_uint(c, g_bridge_stats.t2h_pending);
        put(c, "\r\n");
        if (c->store != NULL)
            put(c, c->store->exists() ? "saved yes\r\n" : "saved no\r\n");
        break;
    case 'C':
        stats_reset(STATS_HOST);
        stats_reset(STATS_TARGET);
        g_bridge_stats.h2t_fwd = 0;
        g_bridge_stats.t2h_fwd = 0;
        put(c, "OK\r\n");
        break;
    case 'W':
        cmd_save(c);
        break;
    case 'R':
        cmd_restore(c);
        break;
    case 'X':
        put(c, "exit\r\n");
        return true;
    case '?':
        put(c, "B <baud>        target baud, 300..3000000\r\n");
        put(c, "F <fmt>         target format, e.g. 8N1, 7E1\r\n");
        put(c, "S               show config, stats, saved state\r\n");
        put(c, "C               clear stats\r\n");
        put(c, "W               save config to flash\r\n");
        put(c, "R               restore defaults, erase saved config\r\n");
        put(c, "X               exit to bridge\r\n");
        break;
    default:
        put(c, "ERR unknown command, ? for help\r\n");
        break;
    }
    return false;
}

void command_init(command_t *c, transport_t *host, transport_t *target, uart_cfg_t *cfg)
{
    c->host = host;
    c->target = target;
    c->cfg = cfg;
    c->store = NULL;
    c->len = 0;
    c->overflow = false;
    c->skip_lf = false;
}

void command_enter(command_t *c)
{
    c->len = 0;
    c->overflow = false;
    c->skip_lf = false;
    put(c, "\r\nOK\r\n> ");
}

bool command_feed(command_t *c, uint8_t ch)
{
    if (ch == '\n' && c->skip_lf) {
        c->skip_lf = false;
        return false;
    }
    c->skip_lf = (ch == '\r');

    if (ch == '\r' || ch == '\n') {
        bool exit = false;
        put(c, "\r\n");
        c->line[c->len] = '\0';
        if (c->overflow)
            put(c, "ERR line too long\r\n");
        else
            exit = exec_line(c);
        c->len = 0;
        c->overflow = false;
        if (exit)
            return true;
        put(c, "> ");
        return false;
    }

    if (ch == 0x08 || ch == 0x7F) {
        if (c->len > 0) {
            c->len--;
            put(c, "\b \b");
        }
        return false;
    }

    if (ch < 0x20 || ch > 0x7E)
        return false;

    if (c->len < CMD_LINE_MAX - 1) {
        char s[2];
        c->line[c->len++] = (char)ch;
        s[0] = (char)ch;
        s[1] = '\0';
        put(c, s);
    } else {
        c->overflow = true;
    }
    return false;
}
