/* libsnd's small assembly modules (VM_DOFF, VM_DON, VM_NOFF) in C for the PC port. */
#include <sys/types.h>
#include <libsnd.h>
#include "snd_vm_int.h"
#include "vm_f.h"

void _SsVmDamperOff(void) { _svm_damper = 0; }
void _SsVmDamperOn(void) { _svm_damper = 2; }

/* Byte 0x1d of the voice record (named "unused" in spu_vm_voice.h) is the noise flag this clears. */
void vmNoiseOff(unsigned char voice)
{
    _svm_voice[voice].unused = 0;
    _svm_voice[voice].vag_id = 0;
    _svm_voice[voice].pitch = 0;
}
