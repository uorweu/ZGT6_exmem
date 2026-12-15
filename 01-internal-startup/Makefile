CROSS_COMPILE ?= arm-none-eabi-
CC = $(CROSS_COMPILE)gcc

CPU_FLAGS = -mcpu=cortex-m4 -mthumb -mfloat-abi=soft
CFLAGS = -Og -g3 -Wall -Wextra -ffreestanding -fno-builtin
LINKER_SCRIPT = STM32F407VGTX_FLASH.ld
SHARED_SOURCES = startup_stm32f407xx.s bootstrap.c
VARIANTS = nor-only nor-external-sram
IMAGES = $(addsuffix /bootstrap.elf,$(VARIANTS))

.PHONY: all $(VARIANTS)

all: $(IMAGES)

nor-only: nor-only/bootstrap.elf
nor-external-sram: nor-external-sram/bootstrap.elf

%/bootstrap.elf: %/main.c $(SHARED_SOURCES) bootstrap.h $(LINKER_SCRIPT) Makefile
	$(CC) $(CPU_FLAGS) $(CPPFLAGS) $(CFLAGS) -I. -nostdlib -T $(LINKER_SCRIPT) \
		$(LDFLAGS) -Wl,-Map=$(@:.elf=.map) $(SHARED_SOURCES) $< -o $@
