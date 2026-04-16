#include "kernel/private.h"

static void DoBreak(gbool shifted) {
  if (gKern.focus_game) {
    // FOCUS IS IN GAME.
    // Switch focus to chat.
    gKern.focus_game = gFALSE;
    if (shifted) {
        gKern.focus_debug = shifted;
        memset_words(CONSOLE_BEGIN, ('.'<<8) + '.', CONSOLE_LEN>>1);
        NowSwitchToChatScreen();
        xSendControlPacket('d', (gbyte*)"DEBUG", 6);
    } else {
        NowSwitchToChatScreen();
    }
  } else {
    // FOCUS IS IN CHAT.
    if (gKern.in_game) {
      // Switch focus to game.
      gKern.focus_game = gTRUE;
      NowSwitchToGameScreen();
    } else {
      // Probaby already in chat, but force it again.
      gKern.focus_game = gFALSE;
      NowSwitchToChatScreen();
    }
  }
}

// For Coco1, 2, or 3 keyboard.
#define BREAKKEY_PROBE_BIT 0x04
#define BREAKKEY_SENSE_BIT 0x40
#define CLEARKEY_PROBE_BIT 0x02
#define CLEARKEY_SENSE_BIT 0x40
#define SHIFTKEY_PROBE_BIT 0x80
#define SHIFTKEY_SENSE_BIT 0x40

gALWAYS_INLINE gbool IsKeyDown(gbyte probe, gbyte sense) {
  gPoke1(Pia0PortB, ~(gbyte)probe);
  gbyte x = gPeek1(Pia0PortA);
  return ((x & sense) == 0);
}

// Break_Handler is called on interrupt.
void Breakkey_Handler(void) {
  if (IsKeyDown(BREAKKEY_PROBE_BIT, BREAKKEY_SENSE_BIT)) {
    // BREAK KEY DOWN
    // Debounce.
    if (!Breakkey.break_key_was_down) {
      Breakkey.break_key_was_down = gTRUE;
      gbool shifted = IsKeyDown(SHIFTKEY_PROBE_BIT, SHIFTKEY_SENSE_BIT);
      DoBreak(shifted);
    }
    SpinBreakkey();
  } else {
    // BREAK KEY UP
    Breakkey.break_key_was_down = gFALSE;
  }
}
