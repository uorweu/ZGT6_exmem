TOOLCHAIN_DIR = $(HOME)/dev/toolchains/stm32/arm-gnu-toolchain-14.2.rel1-x86_64-arm-none-eabi/bin
CC            = $(TOOLCHAIN_DIR)/arm-none-eabi-gcc
OBJCOPY       = $(TOOLCHAIN_DIR)/arm-none-eabi-objcopy
OBJDUMP       = $(TOOLCHAIN_DIR)/arm-none-eabi-objdump
SIZE          = $(TOOLCHAIN_DIR)/arm-none-eabi-size

BOOT_DIR = ../01-internal-startup
EXT_DIR  = ../02-external-startup
INT_DIR  = internal
SRC_DIR  = src
DRV_DIR  = $(SRC_DIR)/drivers
APP_DIR  = $(SRC_DIR)/app
OUT_DIR  = output
OBJ_DIR  = $(OUT_DIR)/obj

EXT_ENTRY_SRC = $(EXT_DIR)/program-entry.c
INT_ENTRY_SRC = $(INT_DIR)/entry.c
INT_START_SRC = $(BOOT_DIR)/startup_stm32f407xx.s

LD_INTERNAL = $(INT_DIR)/program.ld
LD_NOR_ONLY = $(EXT_DIR)/nor-only/program.ld
LD_NOR_SRAM = $(EXT_DIR)/nor-external-sram/program.ld

CPU_FLAGS = -mcpu=cortex-m4 -mthumb -mfloat-abi=soft
INC_FLAGS = -I $(SRC_DIR) -I $(DRV_DIR) -I $(APP_DIR)
DEP_FLAGS = -MMD -MP
CFLAGS    = $(CPU_FLAGS) -Og -g3 -Wall -Wextra -ffreestanding -fno-builtin $(INC_FLAGS) $(DEP_FLAGS)
LDFLAGS   = $(CPU_FLAGS) -nostdlib

APP_SRCS = $(sort $(wildcard $(SRC_DIR)/*.c $(DRV_DIR)/*.c $(APP_DIR)/*.c))
APP_OBJS = $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(APP_SRCS))

EXT_ENTRY_OBJ = $(OBJ_DIR)/ext-program-entry.o
INT_ENTRY_OBJ = $(OBJ_DIR)/int-entry.o
INT_START_OBJ = $(OBJ_DIR)/int-startup.o

OBJS_INTERNAL = $(INT_START_OBJ) $(INT_ENTRY_OBJ) $(APP_OBJS)
OBJS_EXTERNAL = $(EXT_ENTRY_OBJ) $(APP_OBJS)
DEPS          = $(APP_OBJS:.o=.d) $(EXT_ENTRY_OBJ:.o=.d) $(INT_ENTRY_OBJ:.o=.d)

VARIANTS = internal nor-only nor-external-sram

.PHONY: all $(VARIANTS) size clean flash-internal flash-boot-nor flash-boot-nor-sram

all: $(VARIANTS)

internal: $(OUT_DIR)/internal/program.bin $(OUT_DIR)/internal/program.hex $(OUT_DIR)/internal/program.lst
nor-only: $(OUT_DIR)/nor-only/program.bin $(OUT_DIR)/nor-only/program.hex $(OUT_DIR)/nor-only/program.lst
nor-external-sram: $(OUT_DIR)/nor-external-sram/program.bin $(OUT_DIR)/nor-external-sram/program.hex $(OUT_DIR)/nor-external-sram/program.lst

$(OUT_DIR)/internal/program.elf: $(OBJS_INTERNAL) $(LD_INTERNAL)
	@mkdir -p $(dir $@)
	$(CC) $(LDFLAGS) -T $(LD_INTERNAL) -Wl,-Map=$(@:.elf=.map) $(OBJS_INTERNAL) -o $@
	$(SIZE) $@

$(OUT_DIR)/nor-only/program.elf: $(OBJS_EXTERNAL) $(LD_NOR_ONLY)
	@mkdir -p $(dir $@)
	$(CC) $(LDFLAGS) -T $(LD_NOR_ONLY) -Wl,-Map=$(@:.elf=.map) $(OBJS_EXTERNAL) -o $@
	$(SIZE) $@

$(OUT_DIR)/nor-external-sram/program.elf: $(OBJS_EXTERNAL) $(LD_NOR_SRAM)
	@mkdir -p $(dir $@)
	$(CC) $(LDFLAGS) -T $(LD_NOR_SRAM) -Wl,-Map=$(@:.elf=.map) $(OBJS_EXTERNAL) -o $@
	$(SIZE) $@

$(OUT_DIR)/%/program.bin: $(OUT_DIR)/%/program.elf
	$(OBJCOPY) -O binary $< $@

$(OUT_DIR)/%/program.hex: $(OUT_DIR)/%/program.elf
	$(OBJCOPY) -O ihex $< $@

$(OUT_DIR)/%/program.lst: $(OUT_DIR)/%/program.elf
	$(OBJDUMP) -d -S $< > $@

$(EXT_ENTRY_OBJ): $(EXT_ENTRY_SRC)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(INT_ENTRY_OBJ): $(INT_ENTRY_SRC)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(INT_START_OBJ): $(INT_START_SRC)
	@mkdir -p $(dir $@)
	$(CC) $(CPU_FLAGS) -g3 -c $< -o $@

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

size: $(addsuffix /program.elf,$(addprefix $(OUT_DIR)/,$(VARIANTS)))
	$(SIZE) $^

flash-internal: $(OUT_DIR)/internal/program.elf
	openocd -f interface/stlink.cfg -f target/stm32f4x.cfg \
		-c "program $< verify reset exit"

flash-boot-nor:
	openocd -f interface/stlink.cfg -f target/stm32f4x.cfg \
		-c "program $(BOOT_DIR)/nor-only/bootstrap.elf verify reset exit"

flash-boot-nor-sram:
	openocd -f interface/stlink.cfg -f target/stm32f4x.cfg \
		-c "program $(BOOT_DIR)/nor-external-sram/bootstrap.elf verify reset exit"

clean:
	rm -rf $(OUT_DIR)

-include $(DEPS)
