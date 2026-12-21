#include "board.h"
#include "hw_types.h"
#include "hw_memmap.h"
#include "systick.h"
#include "rom.h"
#include "rom_map.h"
#include "gpio.h"

#define BOARD_LED_PIN 0x2

static volatile uint32_t g_millis;

static void SysTickHandler(void)
{
    g_millis++;
}

void board_init(void)
{
    SysTickPeriodSet(80000000UL / 1000UL);
    SysTickIntRegister(SysTickHandler);
    SysTickIntEnable();
    SysTickEnable();
}

uint32_t board_millis(void)
{
    return g_millis;
}

void board_led_set(int on)
{
    MAP_GPIOPinWrite(GPIOA1_BASE, BOARD_LED_PIN, on ? BOARD_LED_PIN : 0);
}

void board_led_toggle(void)
{
    unsigned long cur = MAP_GPIOPinRead(GPIOA1_BASE, BOARD_LED_PIN);
    MAP_GPIOPinWrite(GPIOA1_BASE, BOARD_LED_PIN,
                     (cur & BOARD_LED_PIN) ? 0 : BOARD_LED_PIN);
}
