#ifndef __board_H__
#define __board_H__

#include <stdint.h>

void board_init(void);
uint32_t board_millis(void);
void board_led_set(int on);
void board_led_toggle(void);

#endif
