#include <stdint.h>

extern const uint32_t _sidata[];
extern uint32_t _sdata[];
extern uint32_t _edata[];
extern uint32_t _sbss[];
extern uint32_t _ebss[];

void program(void);

__attribute__((section(".text.entry"))) void program_entry(void) {
  /* .data */
  const uint32_t *source = _sidata;
  for (uintptr_t destination = (uintptr_t)_sdata;
       destination < (uintptr_t)_edata; destination += sizeof(uint32_t)) {
    *(volatile uint32_t *)destination = *source++;
  }
  /* .bss */
  for (uintptr_t destination = (uintptr_t)_sbss; destination < (uintptr_t)_ebss;
       destination += sizeof(uint32_t)) {
    *(volatile uint32_t *)destination = 0;
  }
  program();
  // prevent the program() from ever return
  for (;;) {
  }
}
