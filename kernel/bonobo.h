#ifndef _KERNEL_BONOBO_H_
#define _KERNEL_BONOBO_H_

void gBonoboStartRepeatingNMI(gword micros);
gbyte BonoboRecvChunkTry(gbyte* buf, gword n);
void BonoboSend(const gbyte* addr, gword n);
void Bonobo_Init();
void BonoboMirrorConsole(gbyte subtype, gbyte val);
void PostmortemTrigger(void);
void Postmortem_Asm_Wrapper(void);
extern void gFatalSWI3_entry(void);
void gFatalSWI3_c(void);

#endif  // _KERNEL_BONOBO_H_
