TARGET      := stm32_pwm_gen
BUILD_DIR   := build

XPACK_BIN   := $(HOME)/.local/opt/xpack-arm-none-eabi-gcc-14.2.1-1.1/bin
TOOLCHAIN   := $(if $(wildcard $(XPACK_BIN)/arm-none-eabi-gcc),$(XPACK_BIN)/,)

CC          := $(TOOLCHAIN)arm-none-eabi-gcc
OBJCOPY     := $(TOOLCHAIN)arm-none-eabi-objcopy
SIZE        := $(TOOLCHAIN)arm-none-eabi-size

CFLAGS      := -mcpu=cortex-m3 -mthumb -std=c99 -O2 -Wall -Wextra \
               -ffunction-sections -fdata-sections
LDFLAGS     := -mcpu=cortex-m3 -mthumb -T stm32f103c8.ld \
               --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections

SRCS        := startup_stm32f103.c main.c
OBJS        := $(patsubst %.c,$(BUILD_DIR)/%.o,$(SRCS))

.PHONY: all clean

all: $(BUILD_DIR)/$(TARGET).bin $(BUILD_DIR)/$(TARGET).hex
	@$(SIZE) $(BUILD_DIR)/$(TARGET).elf

$(BUILD_DIR)/$(TARGET).elf: $(OBJS) stm32f103c8.ld
	@mkdir -p $(dir $@)
	$(CC) $(OBJS) $(LDFLAGS) -o $@

$(BUILD_DIR)/$(TARGET).bin: $(BUILD_DIR)/$(TARGET).elf
	$(OBJCOPY) -O binary $< $@

$(BUILD_DIR)/$(TARGET).hex: $(BUILD_DIR)/$(TARGET).elf
	$(OBJCOPY) -O ihex $< $@

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD_DIR)
