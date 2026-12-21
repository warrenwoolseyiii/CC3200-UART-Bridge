#ifndef CONFIG_STORE_H
#define CONFIG_STORE_H

#include <stdbool.h>
#include "config.h"

/* Negative results from config_save(). */
#define CONFIG_STORE_ERR_INVALID  (-1)
#define CONFIG_STORE_ERR_START    (-2)
#define CONFIG_STORE_ERR_OPEN     (-3)
#define CONFIG_STORE_ERR_WRITE    (-4)
#define CONFIG_STORE_ERR_CLOSE    (-5)

/* Each call starts and stops the SimpleLink driver. Call only while the bridge is paused. */

/* Returns true and fills *cfg only if a valid file exists. */
bool config_load(uart_cfg_t *cfg);
/* Returns 0 on success, otherwise a CONFIG_STORE_ERR_* value. */
int config_save(const uart_cfg_t *cfg);
/* Returns 0 if the file was removed or did not exist, -1 otherwise. */
int config_erase(void);
bool config_exists(void);

#endif
