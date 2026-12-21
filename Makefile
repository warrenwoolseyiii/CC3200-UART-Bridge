CC3200_SDK_ROOT ?= C:/ti/CC3200SDK_1.5.0/cc3200-sdk
PORT ?= COM3

PREFIX  := arm-none-eabi
CC      := $(PREFIX)-gcc
OBJCOPY := $(PREFIX)-objcopy

CPU     := -mcpu=cortex-m4
CFLAGS  := -mthumb $(CPU) -ffunction-sections -fdata-sections -std=c99 -g -O0
LDFLAGS := -Wl,--gc-sections

SDK_SL   := $(CC3200_SDK_ROOT)/simplelink
SDK_OSI  := $(CC3200_SDK_ROOT)/oslib
SDK_PROV := $(CC3200_SDK_ROOT)/simplelink_extlib/provisioninglib

IPATH   := $(CC3200_SDK_ROOT)/inc
IPATH  += $(CC3200_SDK_ROOT)/driverlib
IPATH  += $(SDK_SL) $(SDK_SL)/include
IPATH  += $(SDK_OSI) $(SDK_PROV)
CFLAGS += $(addprefix -I,$(IPATH)) $(EXTRA_CFLAGS)

BUILD    := build
LDSCRIPT := $(CC3200_SDK_ROOT)/example/blinky/gcc/blinky.ld
LIBDRIVER := $(CC3200_SDK_ROOT)/driverlib/gcc/exe/libdriver.a
LIBSL     := $(SDK_SL)/gcc/exe/libsimplelink_nonos.a

SRCS := main.c pinmux.c board.c ringbuf.c stats.c transport_uart.c bridge.c escape.c command.c config_codec.c config_store.c simplelink_handlers.c $(CC3200_SDK_ROOT)/example/common/startup_gcc.c
OBJS := $(addprefix $(BUILD)/,$(notdir $(SRCS:.c=.o)))

VPATH := .:$(CC3200_SDK_ROOT)/example/common

.PHONY: all clean flash monitor test

# host C compiler detection (arm-none-eabi-gcc does not count)
HOSTCC := $(firstword $(shell where gcc 2>nul))
ifeq ($(strip $(HOSTCC)),)
HOSTCC := $(firstword $(shell where cc 2>nul))
endif
ifeq ($(strip $(HOSTCC)),)
HOSTCC := $(firstword $(shell where clang 2>nul))
endif

all: $(BUILD)/firmware.bin

flash: $(BUILD)/firmware.bin
	cc3200tool -p $(PORT) --reset prompt write_file $< /sys/mcuimg.bin

monitor:
	python -m serial.tools.miniterm $(PORT) 115200

test: | $(BUILD)
ifeq ($(strip $(HOSTCC)),)
	@echo "no host C compiler on PATH; falling back to MSVC via test\run_tests.bat"
	test\run_tests.bat
else
	$(HOSTCC) -std=c99 -Wall -Wextra -Werror -I. -o $(BUILD)/test_ringbuf.exe test/test_ringbuf.c ringbuf.c
	$(BUILD)/test_ringbuf.exe
	$(HOSTCC) -std=c99 -Wall -Wextra -Werror -I. -o $(BUILD)/test_escape.exe test/test_escape.c escape.c
	$(BUILD)/test_escape.exe
	$(HOSTCC) -std=c99 -Wall -Wextra -Werror -I. -o $(BUILD)/test_config_codec.exe test/test_config_codec.c config_codec.c
	$(BUILD)/test_config_codec.exe
	$(HOSTCC) -std=c99 -Wall -Wextra -Werror -I. -o $(BUILD)/test_command.exe test/test_command.c command.c stats.c
	$(BUILD)/test_command.exe
	$(HOSTCC) -std=c99 -Wall -Wextra -Werror -I. -o $(BUILD)/test_bridge.exe test/test_bridge.c bridge.c escape.c command.c stats.c
	$(BUILD)/test_bridge.exe
endif

$(BUILD):
	-mkdir $(BUILD)

# Rebuild all objects when CFLAGS/EXTRA_CFLAGS change: the stamp is rewritten
# only when the flags differ from the recorded ones.
STAMP := $(BUILD)/cflags.stamp
$(shell mkdir -p $(BUILD))
ifneq ($(wildcard $(STAMP)),)
OLD_CFLAGS := $(file < $(STAMP))
endif
ifneq ($(strip $(OLD_CFLAGS)),$(strip $(CFLAGS)))
$(file > $(STAMP),$(CFLAGS))
endif

$(OBJS): $(STAMP) | $(BUILD)

$(BUILD)/%.o: %.c
	$(CC) $(CFLAGS) -MD -Dgcc -c -o $@ $<

$(BUILD)/firmware.axf: $(OBJS)
	$(CC) $(CFLAGS) -T $(LDSCRIPT) --entry ResetISR $(LDFLAGS) -o $@ $(OBJS) $(LIBSL) $(LIBDRIVER) -lm -lc -lgcc

$(BUILD)/firmware.bin: $(BUILD)/firmware.axf
	$(OBJCOPY) -O binary $< $@

clean:
	rm -rf $(BUILD)

-include $(OBJS:.o=.d)
