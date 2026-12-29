#include "kernel/public.h"

void setup() {
  gNetworkLog("crash test: triggering SWI");
  asm volatile(
      "  lda #$12\n"
      "  ldb #$34\n"
      "  ldx #$5678\n"
      "  ldy #$9ABC\n"
      "  ldu #$DEF0\n"
      "  swi\n");
}

void loop() {}
