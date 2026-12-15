#include "bootstrap.h"

int main(void) {
  fsmc_init_nor();
  jump();
}
