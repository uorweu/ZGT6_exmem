TOOLCHAIN ?= $(HOME)/dev/toolchains/stm32/arm-gnu-toolchain-14.2.rel1-x86_64-arm-none-eabi
CC = $(TOOLCHAIN)/bin/arm-none-eabi-gcc
SIZE = $(TOOLCHAIN)/bin/arm-none-eabi-size
OBJCOPY = $(TOOLCHAIN)/bin/arm-none-eabi-objcopy
CPU = -mcpu=cortex-m4 -mthumb -mfloat-abi=soft
CPPFLAGS = -DSTM32F407xx -Ivendor/st -Ivendor/cmsis
CFLAGS = $(CPU) -std=c11 -O0 -g3 -ffreestanding -fno-common \
         -ffunction-sections -fdata-sections -fno-unwind-tables \
         -fno-asynchronous-unwind-tables -Wall -Wextra -MMD -MP
LDFLAGS = $(CPU) -nostdlib -TSTM32F407VGTX_FLASH.ld \
          -Wl,--build-id=none,--gc-sections,-Map=build/internal-blink.map
OBJECTS = build/startup_stm32f407xx.o build/system_stm32f4xx.o build/main.o build/blink.o
CRT_NAMES = crti.o crtbegin.o crtend.o crtn.o
CRT = $(foreach file,$(CRT_NAMES),$(shell $(CC) $(CPU) -print-file-name=$(file)))
HEADERS = vendor/st/stm32f4xx.h vendor/st/stm32f407xx.h vendor/st/system_stm32f4xx.h \
          vendor/cmsis/core_cm4.h vendor/cmsis/cmsis_version.h \
          vendor/cmsis/cmsis_compiler.h vendor/cmsis/cmsis_gcc.h vendor/cmsis/mpu_armv7.h

.PHONY: all clean headers inspect
all: build/internal-blink.elf build/internal-blink.bin

headers:
	python3 fetch_headers.py

$(HEADERS):
	@echo "Missing official header: $@. Run: make -C internal-blink headers"
	@exit 1

build:
	mkdir -p $@

build/%.o: %.c | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/system_stm32f4xx.o: vendor/st/system_stm32f4xx.c $(HEADERS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build/startup_stm32f407xx.o: vendor/st/startup_stm32f407xx.s | build
	$(CC) $(CPU) -g3 -c $< -o $@

build/internal-blink.elf: $(OBJECTS) STM32F407VGTX_FLASH.ld
	$(CC) $(LDFLAGS) $(word 1,$(CRT)) $(word 2,$(CRT)) $(OBJECTS) \
	  -Wl,--start-group -lc -lgcc -lnosys -Wl,--end-group \
	  $(word 3,$(CRT)) $(word 4,$(CRT)) -o $@
	$(SIZE) $@

build/internal-blink.bin: build/internal-blink.elf
	$(OBJCOPY) -O binary $< $@

inspect: build/internal-blink.elf
	$(TOOLCHAIN)/bin/arm-none-eabi-nm -n $<

clean:
	rm -rf build

-include $(OBJECTS:.o=.d)
