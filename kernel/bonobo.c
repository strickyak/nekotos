#if NET_TYPE_bonobo

#include "kernel/private.h"

#define bCONTROL (NET_PORT+0)
#define bSTATUS (NET_PORT+1)
#define bDATA (NET_PORT+2)

#define bOKAY 0
#define bNOTYET 1

// Low Level Hardware Interface

#if CONSOLE_MIRROR
static gbool bSendControlTry(gbyte c) {
  gPoke1(bCONTROL, c);
  for (gword i = 0; i < 2000; i++) {
    if (gPeek1(bCONTROL) == 'b') {
      return gTRUE;
    }
  }
  return gFALSE;
}

void BonoboMirrorConsole(gbyte subtype, gbyte val) {
  if (gKern.bonobo_busy || gKern.postmortem_active) return;
  gbyte cc_value = gIrqSaveAndDisable();
  if (!gKern.bonobo_busy && !gKern.postmortem_active) {
    gKern.bonobo_busy = gTRUE;
    if (subtype >= 2) {
      if (bSendControlTry(101)) {
        gPoke1(bDATA, subtype);
        bSendControlTry(244);
      }
    } else {
      if (bSendControlTry(102)) {
        gPoke1(bDATA, subtype);
        gPoke1(bDATA, val);
        bSendControlTry(244);
      }
    }
    gKern.bonobo_busy = gFALSE;
  }
  gIrqRestore(cc_value);
}
#endif

void bSendControl(gbyte c) {
  gbyte status;
  gbool prev_busy = gKern.bonobo_busy;
  gKern.bonobo_busy = gTRUE;

  gPoke1(bCONTROL, c);

  for (gword i = 0; i < 55555; i++) {
    status = gPeek1(bCONTROL);

    // Good status is 'b' for bonobo.
    if (status == 'b') {
      gKern.bonobo_busy = prev_busy;
      return;
    }
  }
  // Keep bonobo_busy = gTRUE so gFatal's PutStr does not recurse into Bonobo.
  gFatal("BONOBO", status);
}

void bSendData(const gbyte* p, gword n) {
  for (gword i = 0; i < n; i++) {
    gPoke1(bDATA, p[i]);
  }
}

void bReceiveData(gbyte* p, gword n) {
  for (gword i = 0; i < n; i++) {
    p[i] = gPeek1(bDATA);
  }
}

// Mid Level Operations

gword bQueryAvailableFromMcp() {
  gword x;
  bSendControl(250);
  bReceiveData((gbyte*)&x, sizeof x);
  return x;
}

void bReadFromMcp(gbyte* p, gword n) {
  gAssert(1 <= n);
  gAssert(n <= 100);
  bSendControl(n);
  bReceiveData(p, n);
}

void bWriteToMcp(const gbyte* p, gword n) {
  gAssert(1 <= n);
  gAssert(n <= 100);

  bSendControl(n + 100);
  bSendData(p, n);
  bSendControl(251);  // Push
}

// High Level Interface

errnum BonoboRecvChunkTry(gbyte* buf, gword n) {
  gbyte cc_value = gIrqSaveAndDisable();
  gAssert(1 <= n);
  gAssert(n <= 100);
  gKern.bonobo_busy = gTRUE;

  gword available = bQueryAvailableFromMcp();
  if (n > available) {
    gKern.bonobo_busy = gFALSE;
    gIrqRestore(cc_value);
    return bNOTYET;
  }
  bReadFromMcp(buf, n);
  gKern.bonobo_busy = gFALSE;
  gIrqRestore(cc_value);
  return bOKAY;
}

void BonoboSend(const gbyte* addr, gword n) {
  gbyte cc_value = gIrqSaveAndDisable();
  gAssert(1 <= n);
  gAssert(n <= 100);
  gKern.bonobo_busy = gTRUE;
  bWriteToMcp(addr, n);
  gKern.bonobo_busy = gFALSE;
  gIrqRestore(cc_value);
}

void gBonoboStartRepeatingNMI(gword micros) {
  gbyte cc_value = gIrqSaveAndDisable();
  gKern.bonobo_busy = gTRUE;

  bSendControl(102);  // 102 = sending 2 byte parameter.
  bSendData((const gbyte*)&micros, 2);
  bSendControl(248);  // 248 = Start Programmable Timer
  gKern.bonobo_busy = gFALSE;
  PutStr("+NMI ");

  gIrqRestore(cc_value);
}

void Bonobo_Init() {
  gKern.bonobo_busy = gTRUE;
  bSendControl(252);  // Probe for Bonobo Hardware
  gKern.bonobo_busy = gFALSE;
  PutChar('B');
}

#endif  // NET_TYPE_bonobo
