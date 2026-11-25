/* libsnd's small assembly modules (VM_DOFF, VM_DON, VM_NOFF) in C for the PC port. */
#include <sys/types.h>
#include <libsnd.h>
#include "snd_vm_int.h"
#include "vm_f.h"

void _SsVmDamperOff(void) { _svm_damper = 0; }
void _SsVmDamperOn(void) { _svm_damper = 2; }

/* The SPU's voice registers (0x1f801c00 on the console), which SsUtGetVVol reads back. The
   port has no register block; the volumes libsnd last queued for each voice stand in for it. */
extern unsigned short _svm_sreg_buf[];
unsigned short *_svm_sreg = _svm_sreg_buf;

/* The SPU's register block (0x1f801c00 on the console), which _SsInit clears directly. */
unsigned short gPortSpuRegs[0x200];
