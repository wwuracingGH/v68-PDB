PREFIX  = arm-none-eabi-
CC      = $(PREFIX)gcc
OBJCOPY = $(PREFIX)objcopy
SIZE    = $(PREFIX)size

TARGET    = v68pdb
BUILD_DIR = build
LDSCRIPT  = STM32H533xx_FLASH.ld

FREERTOS      = Drivers/FreeRTOS-Kernel
FREERTOS_PORT = $(FREERTOS)/portable/GCC/ARM_CM33_NTZ/non_secure
HAL           = Drivers/STM32H5xx_HAL_Driver
DEFS          = definitions

# STM32CubeH5 V1.7.0 HAL, copied from CubeMX's generated MX/Drivers. Modules are switched on in
# Core/Inc/stm32h5xx_hal_conf.h (CubeMX generated). Builds every driver file in the folder
HAL_SOURCES = $(wildcard $(HAL)/Src/*.c)

C_SOURCES = \
	$(wildcard Core/Src/*.c) \
	Drivers/printf/printf.c \
	$(FREERTOS)/tasks.c \
	$(FREERTOS)/list.c \
	$(FREERTOS)/queue.c \
	$(FREERTOS)/timers.c \
	$(FREERTOS)/portable/MemMang/heap_1.c \
	$(FREERTOS_PORT)/port.c \
	$(FREERTOS_PORT)/portasm.c \
	$(HAL_SOURCES)

ASM_SOURCES = Core/Startup/startup_stm32h533xx.s

MCU = -mcpu=cortex-m33 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard

INCLUDES = \
	-ICore/Inc \
	-IDrivers/CMSIS/Core/Include \
	-IDrivers/CMSIS/Device/ST/STM32H5/Include \
	-IDrivers/printf \
	-I$(DEFS) \
	-I$(DEFS)/outputs \
	-I$(FREERTOS)/include \
	-I$(FREERTOS_PORT) \
	-I$(HAL)/Inc \
	-I$(HAL)/Inc/Legacy

CFLAGS  = $(MCU) -DSTM32H533xx -DUSE_HAL_DRIVER $(INCLUDES) -Og -g3 -Wall -Wextra \
          -ffunction-sections -fdata-sections -MMD -MP
ASFLAGS = $(MCU) -g3 -x assembler-with-cpp
LDFLAGS = $(MCU) -T$(LDSCRIPT) --specs=nano.specs --specs=nosys.specs \
          -Wl,--gc-sections -Wl,-Map=$(BUILD_DIR)/$(TARGET).map -Wl,--print-memory-usage

# Bench bring-up build: `make hwtest` builds and flashes it, `make HW_TEST=1` only builds it
# (see HW_TEST.md). Own build folder so its objects never mix with the normal build
ifeq ($(HW_TEST),1)
BUILD_DIR = build_hwtest
CFLAGS   += -DHW_TEST
endif

OBJECTS = $(addprefix $(BUILD_DIR)/,$(C_SOURCES:.c=.o) $(ASM_SOURCES:.s=.o))

# ST's HAL trips -Wextra on unused params/vars. Quiet it for HAL objects only, our code keeps full warnings
$(BUILD_DIR)/$(HAL)/%.o: CFLAGS += -Wno-unused-parameter -Wno-unused-variable

all: $(BUILD_DIR)/$(TARGET).elf

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: %.s
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD_DIR)/$(TARGET).elf: $(OBJECTS)
	$(CC) $(OBJECTS) $(LDFLAGS) -o $@
	$(SIZE) $@

clean:
	rm -rf build build_hwtest

program: $(BUILD_DIR)/$(TARGET).elf
	openocd -f interface/stlink.cfg -f target/stm32h5x.cfg -c "program $< verify reset exit"

# Flash over SWD (ST-Link) with STM32CubeProgrammer: from PATH, else the copy inside STM32CubeIDE.
# Override with CUBEPROG=/path/to/STM32_Programmer_CLI
CUBEPROG ?= $(firstword $(shell command -v STM32_Programmer_CLI 2>/dev/null) \
              $(wildcard /opt/st/stm32cubeide_*/plugins/*cubeprogrammer*/tools/bin/STM32_Programmer_CLI))

flash: $(BUILD_DIR)/$(TARGET).elf
	$(if $(CUBEPROG),,$(error STM32_Programmer_CLI not found, install STM32CubeIDE or set CUBEPROG=))
	$(CUBEPROG) -c port=SWD -w $< -v -rst

# Bench test firmware (HW_TEST.md): build it and flash it
hwtest:
	$(MAKE) HW_TEST=1 flash

# Prebuilt bench test firmware that Windows testers flash with tools/flash_hwtest.bat.
# Run this and commit the .hex whenever the firmware changes
HWTEST_HEX = tools/firmware/v68pdb_hwtest.hex
hwtest-hex:
	$(MAKE) HW_TEST=1 all
	@mkdir -p $(dir $(HWTEST_HEX))
	$(OBJCOPY) -O ihex build_hwtest/$(TARGET).elf $(HWTEST_HEX)

-include $(OBJECTS:.o=.d)

.PHONY: all clean program flash hwtest hwtest-hex
