#if NET_TYPE_bonobo && POSTMORTEM

#include <stddef.h>

#include "kernel/private.h"

// Compile-time verification of struct kern offsets used by naked asm below
// and by tfr9/v5 tether's -just-decode-pm postmortem analyzer.
typedef char _pm_chk_saved_sp[(offsetof(struct kern, saved_stack_pointer) == 12) ? 1 : -1];
typedef char _pm_chk_pm_sp[(offsetof(struct kern, postmortem_sp) == 14) ? 1 : -1];
typedef char _pm_chk_pm_act[(offsetof(struct kern, postmortem_active) == 16) ? 1 : -1];
typedef char _pm_chk_busy[(offsetof(struct kern, bonobo_busy) == 17) ? 1 : -1];

#define PM_XSTR(x) #x
#define PM_STR(x) PM_XSTR(x)

void gFatalSWI3_c(void) {
  gFatal("SWI3", gKern.saved_stack_pointer);
}

// Naked SWI3 vector entry + zero-stack 16K RAM postmortem dumper.
// When gKern.postmortem_active is non-zero, SWI3 saves the exact hardware SP
// (pointing at the 12-byte CC/A/B/DP/X/Y/U/PC frame) into gKern.postmortem_sp
// and streams $0000..$3FFF to Bonobo via commands 247 (PM_BEGIN), 164+data+246
// (PM_PUSH), and 245 (PM_END) without touching a single byte of stack.
void Postmortem_Asm_Wrapper(void) {
  asm volatile(
      "\n"
      "  .globl _gFatalSWI3_entry    \n"
      "_gFatalSWI3_entry:            \n"
      "  tst _gKern+16               \n"  // postmortem_active?
      "  bne _PostmortemDump         \n"
      "  sts _gKern+12               \n"  // saved_stack_pointer
      "  jmp _gFatalSWI3_c           \n"
      "                              \n"
      "_PostmortemDump:              \n"
      "  orcc #$50                   \n"  // Disable IRQ & FIRQ
      "  sts _gKern+14               \n"  // postmortem_sp
      "  ldu #" PM_STR(NET_PORT) "   \n"  // U = bCONTROL ($FF68), 2,U = bDATA
      "                              \n"
      "  lda #247                    \n"  // PM_BEGIN (aborts any in-flight cmd)
      "  sta 0,u                     \n"
      "  ldy #20000                  \n"
      "_pm_wait_begin:               \n"
      "  lda 0,u                     \n"
      "  cmpa #$62                   \n"  // 'b'
      "  beq _pm_begin_ok            \n"
      "  leay -1,y                   \n"
      "  bne _pm_wait_begin          \n"
      "  bra _PostmortemSpin         \n"
      "                              \n"
      "_pm_begin_ok:                 \n"
      "  ldx #$0000                  \n"  // RAM start
      "                              \n"
      "_pm_chunk_loop:               \n"
      "  lda #164                    \n"  // 100 + 64 bytes
      "  sta 0,u                     \n"
      "  ldy #20000                  \n"
      "_pm_wait_164:                 \n"
      "  lda 0,u                     \n"
      "  cmpa #$62                   \n"
      "  beq _pm_send_64             \n"
      "  leay -1,y                   \n"
      "  bne _pm_wait_164            \n"
      "  bra _PostmortemSpin         \n"
      "                              \n"
      "_pm_send_64:                  \n"
      "  ldb #64                     \n"
      "_pm_byte_loop:                \n"
      "  lda ,x+                     \n"
      "  sta 2,u                     \n"
      "  decb                        \n"
      "  bne _pm_byte_loop           \n"
      "                              \n"
      "  lda #246                    \n"  // PM_PUSH
      "  sta 0,u                     \n"
      "  ldy #20000                  \n"
      "_pm_wait_246:                 \n"
      "  lda 0,u                     \n"
      "  cmpa #$62                   \n"
      "  beq _pm_next_chunk          \n"
      "  leay -1,y                   \n"
      "  bne _pm_wait_246            \n"
      "  bra _PostmortemSpin         \n"
      "                              \n"
      "_pm_next_chunk:               \n"
      "  cmpx #$4000                 \n"
      "  blo _pm_chunk_loop          \n"
      "                              \n"
      "  lda #245                    \n"  // PM_END
      "  sta 0,u                     \n"
      "  ldy #20000                  \n"
      "_pm_wait_245:                 \n"
      "  lda 0,u                     \n"
      "  cmpa #$62                   \n"
      "  beq _PostmortemSpin         \n"
      "  leay -1,y                   \n"
      "  bne _pm_wait_245            \n"
      "                              \n"
      "_PostmortemSpin:              \n"
      "  ldx #$0400                  \n"
      "_pm_spin_loop:                \n"
      "  ldd ,x                      \n"
      "  addd #1                     \n"
      "  std ,x                      \n"
      "  bra _pm_spin_loop           \n");
  gPoke2(0, gFatalSWI3_c);
}

void PostmortemTrigger(void) {
  // Only execute SWI3 if setup() has already installed the CoCo 2 relay at $0100.
  if (!gKern.postmortem_active && gPeek1(0x0100) == OPCODE_JMP_Extended) {
    gKern.postmortem_active = gTRUE;
    asm volatile("swi3");
  }
}

#endif  // NET_TYPE_bonobo && POSTMORTEM
