# ============================================================================
# Makefile — STM32F407 bare-metal driver library
# Usage:
#   make EXAMPLE=01_gpio_button_led        # build a specific example
#   make EXAMPLE=01_gpio_button_led clean  # remove build artefacts
#   make flash EXAMPLE=01_gpio_button_led  # flash via st-flash
# ============================================================================

# Default example (override on the command line)
EXAMPLE ?= 01_gpio_button_led

# ---- Toolchain -------------------------------------------------------------
TOOLCHAIN_PREFIX := arm-none-eabi
CC      := $(TOOLCHAIN_PREFIX)-gcc
AS      := $(TOOLCHAIN_PREFIX)-gcc   # use GCC as assembler driver (handles -x)
OBJCOPY := $(TOOLCHAIN_PREFIX)-objcopy
SIZE    := $(TOOLCHAIN_PREFIX)-size
GDB     := $(TOOLCHAIN_PREFIX)-gdb

# ---- Paths -----------------------------------------------------------------
BUILD_DIR   := build/$(EXAMPLE)
TARGET      := $(BUILD_DIR)/firmware

STARTUP_DIR := startup
LINKER_DIR  := linker
SRC_DIR     := src
INC_DIR     := inc
EXAMPLE_DIR := examples/$(EXAMPLE)

CMSIS_DEVICE_INC := Drivers/CMSIS/Device/ST/STM32F4xx/Include
CMSIS_CORE_INC   := Drivers/CMSIS/Core/Include

# ---- Sources ---------------------------------------------------------------
# All driver sources that currently exist (wildcard allows incremental growth)
DRIVER_SOURCES := $(wildcard $(SRC_DIR)/*.c)

C_SOURCES := \
    $(DRIVER_SOURCES) \
    $(EXAMPLE_DIR)/main.c

AS_SOURCES := \
    $(STARTUP_DIR)/startup_stm32f407.s

# ---- CPU / ABI flags (shared by C compiler and assembler) ------------------
CPU_FLAGS := \
    -mcpu=cortex-m4 \
    -mthumb \
    -mfpu=fpv4-sp-d16 \
    -mfloat-abi=hard

# ---- C compilation flags ---------------------------------------------------
CFLAGS := \
    $(CPU_FLAGS) \
    -DSTM32F407xx \
    -Wall \
    -Wextra \
    -Wpedantic \
    -Wno-unused-parameter \
    -Og \
    -g3 \
    -ffunction-sections \
    -fdata-sections \
    -MMD \
    -MP \
    -std=c11 \
    -I $(INC_DIR) \
    -I $(CMSIS_DEVICE_INC) \
    -I $(CMSIS_CORE_INC)

# ---- Assembler flags -------------------------------------------------------
ASFLAGS := \
    $(CPU_FLAGS) \
    -x assembler-with-cpp \
    -Wall \
    -MMD \
    -MP

# ---- Linker flags ----------------------------------------------------------
LDFLAGS := \
    $(CPU_FLAGS) \
    -T $(LINKER_DIR)/stm32f407vg.ld \
    --specs=nosys.specs \
    --specs=nano.specs \
    -Wl,--gc-sections \
    -Wl,--no-warn-rwx-segments \
    -Wl,-Map=$(TARGET).map,--cref \
    -Wl,--print-memory-usage

# ---- Object file lists -----------------------------------------------------
C_OBJECTS  := $(addprefix $(BUILD_DIR)/, $(notdir $(C_SOURCES:.c=.o)))
AS_OBJECTS := $(addprefix $(BUILD_DIR)/, $(notdir $(AS_SOURCES:.s=.o)))
ALL_OBJECTS := $(C_OBJECTS) $(AS_OBJECTS)
DEPS := $(ALL_OBJECTS:.o=.d)

# ---- Search paths (for pattern rules) --------------------------------------
vpath %.c $(SRC_DIR) $(EXAMPLE_DIR)
vpath %.s $(STARTUP_DIR)

# ============================================================================
# Top-level targets
# ============================================================================

.PHONY: all clean flash size

all: $(TARGET).bin size

# ---- ELF → BIN conversion -------------------------------------------------
$(TARGET).bin: $(TARGET).elf
	$(OBJCOPY) -O binary $< $@

# ---- Link ------------------------------------------------------------------
$(TARGET).elf: $(ALL_OBJECTS) | $(BUILD_DIR)
	$(CC) $(LDFLAGS) $^ -o $@

# ---- Compile C sources -----------------------------------------------------
$(BUILD_DIR)/%.o: %.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# ---- Assemble startup ------------------------------------------------------
$(BUILD_DIR)/%.o: %.s | $(BUILD_DIR)
	$(AS) $(ASFLAGS) -c $< -o $@

# ---- Create build directory ------------------------------------------------
$(BUILD_DIR):
	mkdir -p $@

# ---- Show binary sizes -----------------------------------------------------
size: $(TARGET).elf
	$(SIZE) --format=berkeley $<

# ---- Flash via st-flash (requires board connected) -------------------------
flash: $(TARGET).bin
	st-flash --reset write $< 0x08000000

# ---- Remove build artefacts ------------------------------------------------
clean:
	rm -rf build/

# ---- Auto-generated header dependency files --------------------------------
-include $(DEPS)
