# ==============================================================================
# TM4C123G MiniScope - macOS / Linux ARM-GCC Makefile
# 用法:
#   make        -> 编译生成 build/miniscope.elf 与 build/miniscope.bin
#   make flash  -> 通过板载 DEBUG USB (TI ICDI / OpenOCD) 一键烧录并复位运行
#   make clean  -> 清理编译产物
# ==============================================================================

TARGET       := miniscope
BUILD_DIR    := build
TIVAWARE_DIR ?= tivaware

# 优先使用本机完整版 xPack ARM GCC (含 newlib/nano.specs)，否则回退到系统 PATH
XPACK_BIN    := $(HOME)/.local/opt/xpack-arm-none-eabi-gcc-14.2.1-1.1/bin
TOOLCHAIN    := $(if $(wildcard $(XPACK_BIN)/arm-none-eabi-gcc),$(XPACK_BIN)/,)

CC           := $(TOOLCHAIN)arm-none-eabi-gcc
OBJCOPY      := $(TOOLCHAIN)arm-none-eabi-objcopy
SIZE         := $(TOOLCHAIN)arm-none-eabi-size
OPENOCD      ?= $(if $(wildcard /opt/homebrew/bin/openocd),/opt/homebrew/bin/openocd,openocd)

MCU_FLAGS    := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
DEFS         := -DPART_TM4C123GH6PM -DTARGET_IS_TM4C123_RB1 -Dgcc
INCLUDES     := -Iinc -I$(TIVAWARE_DIR)

CFLAGS       := $(MCU_FLAGS) $(DEFS) $(INCLUDES) \
                -std=c99 -O2 -g3 -Wall -Wextra -Wno-unused-parameter \
                -ffunction-sections -fdata-sections

# --specs=nano.specs + -u _printf_float 确保 snprintf 支持 %.2f 浮点格式化
LDFLAGS      := $(MCU_FLAGS) -T gcc/tm4c123g.ld \
                --specs=nano.specs --specs=nosys.specs -u _printf_float \
                -Wl,--gc-sections -Wl,-Map=$(BUILD_DIR)/$(TARGET).map
LDLIBS       := -lm

APP_SRCS     := \
	gcc/startup_gcc.c \
	src/main.c \
	src/scope_adc.c \
	src/scope_dsp.c \
	src/scope_fft.c \
	src/st7735.c \
	src/scope_ui.c \
	src/scope_input.c \
	src/scope_calib_pwm.c

DRV_SRCS     := \
	$(TIVAWARE_DIR)/driverlib/adc.c \
	$(TIVAWARE_DIR)/driverlib/cpu.c \
	$(TIVAWARE_DIR)/driverlib/fpu.c \
	$(TIVAWARE_DIR)/driverlib/gpio.c \
	$(TIVAWARE_DIR)/driverlib/interrupt.c \
	$(TIVAWARE_DIR)/driverlib/pwm.c \
	$(TIVAWARE_DIR)/driverlib/ssi.c \
	$(TIVAWARE_DIR)/driverlib/sysctl.c \
	$(TIVAWARE_DIR)/driverlib/systick.c \
	$(TIVAWARE_DIR)/driverlib/timer.c \
	$(TIVAWARE_DIR)/driverlib/uart.c \
	$(TIVAWARE_DIR)/driverlib/udma.c

SRCS         := $(APP_SRCS) $(DRV_SRCS)
OBJS         := $(patsubst %.c,$(BUILD_DIR)/%.o,$(SRCS))

.PHONY: all clean flash

all: $(BUILD_DIR)/$(TARGET).bin
	@$(SIZE) $(BUILD_DIR)/$(TARGET).elf

$(BUILD_DIR)/$(TARGET).elf: $(OBJS) gcc/tm4c123g.ld
	@mkdir -p $(dir $@)
	$(CC) $(OBJS) $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD_DIR)/$(TARGET).bin: $(BUILD_DIR)/$(TARGET).elf
	$(OBJCOPY) -O binary $< $@

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

flash: $(BUILD_DIR)/$(TARGET).elf
	$(OPENOCD) -f board/ti_ek-tm4c123gxl.cfg \
		-c "reset_config none" \
		-c "init; reset halt; flash write_image erase $(BUILD_DIR)/$(TARGET).elf; reset run; shutdown"

clean:
	rm -rf $(BUILD_DIR)
