/* LIBSND VM_KEY and UT_KEY (Runtime Library 4.3), decompiled from the assembly in
 * src/lib/snd/vm_key.s and src/lib/snd/ut_key.s for the PC port. Field offsets in the comments
 * are those the assembly uses. */
#include <sys/types.h>
#include <libsnd.h>
#include "snd_int.h"
#include "snd_vm_int.h"
#include "spu_vm_cur.h"
#include "spu_vm_voice.h"
#include "vm_f.h"
#include "vm_vsu.h"
#include "vm_nowon.h"
#include "vm_aloc2.h"
#include "vm_n2p.h"
#include "vm_no1.h"

#define SEQ_SEP_SE 33 /* the seq/sep number sound effects and SsUt calls key voices under */

extern long _snd_vmask;
extern long _snd_ev_flag;
extern ProgAtr *_svm_pg;
extern VagAtr *_svm_tn;
extern VabHdr *_svm_vh;
unsigned char _SsVmAlloc(void);
void _SsVmKeyOffNow(short unused);
int _SsVmSelectToneAndVag(unsigned char *tones, unsigned char *vags);

/* VM_NOFF (0x1d of the voice record is keystat) */
void vmNoiseOff(unsigned char voice)
{
    _svm_voice[voice].keystat = 0;
    _svm_voice[voice].vag_id = 0;
    _svm_voice[voice].pitch = 0;
}

int _SsVmKeyOff(short seq_sep_no, short vab_id, short prog, unsigned short note)
{
    int voice, count = 0;

    for (voice = 0; (unsigned char)voice < _SsVmMaxVoice; voice++) {
        SpuVmVoice *v = &_svm_voice[(unsigned char)voice];
        if (_snd_vmask & (1 << (unsigned char)voice))
            continue;
        if (v->note != (short)note || v->prog != prog || v->seq_sep_no != seq_sep_no || v->vab_id != vab_id)
            continue;
        if (v->vag_id == 255) {
            vmNoiseOff((unsigned char)voice);
        } else {
            _svm_cur.voice = (unsigned char)voice;
            _SsVmKeyOffNow(0);
        }
        count++;
    }
    return count;
}

int _SsVmKeyOn(short seq_sep_no, short vab_id, short prog, unsigned short note,
               unsigned short voll, unsigned short volr)
{
    SndSeqScore *score = &_ss_score[seq_sep_no & 0xff][(seq_sep_no & 0xff00) >> 8];
    unsigned char vags[128];
    unsigned char tones[128];
    unsigned char i, count;
    int result = 0;

    if (_SsVmVSetUp(vab_id, prog) != 0)
        return -1;
    _svm_cur.seq_sep_no = seq_sep_no;
    _svm_cur.note = note;
    _svm_cur.fine = 0;
    if (seq_sep_no == SEQ_SEP_SE)
        _svm_cur.vol = voll;
    else
        _svm_cur.vol = (int)(voll * score->vol[score->channel]) / 127;
    _svm_cur.pan = volr;
    _svm_cur.prog_mvol = _svm_pg[prog].mvol;
    _svm_cur.prog_mpan = _svm_pg[prog].mpan;
    _svm_cur.tones = _svm_pg[prog].tones;
    if (!(_svm_cur.prog_index < _svm_vh->ps))
        return -1;

    if (voll == 0)
        return _SsVmKeyOff(seq_sep_no, vab_id, prog, note);

    count = _SsVmSelectToneAndVag(tones, vags);
    for (i = 0; i < count; i++) {
        VagAtr *t;
        unsigned char voice;

        _svm_cur.vag_idx = vags[i];
        _svm_cur.tone = tones[i];
        t = &_svm_tn[(unsigned short)((signed char)tones[i] + _svm_cur.prog_index * 16)];
        _svm_cur.tone_prior = t->prior;
        _svm_cur.tone_vol = t->vol;
        _svm_cur.tone_pan = t->pan;
        _svm_cur.tone_center = t->center;
        _svm_cur.tone_shift = t->shift;
        _svm_cur.tone_mode = t->mode;
        voice = _SsVmAlloc();
        _svm_cur.voice = voice;
        if (voice < _SsVmMaxVoice) {
            SpuVmVoice *v = &_svm_voice[voice];
            v->keystat = 1;
            v->age = 0;
            v->seq_sep_no = seq_sep_no;
            v->vab_id = (signed char)_svm_cur.vab_id;
            v->prog_index = _svm_cur.prog_index;
            v->prog = prog;
            if (seq_sep_no != SEQ_SEP_SE) {
                v->vol = voll;
                v->channel = score->channel;
            }
            v->pan = volr;
            v->tone = _svm_cur.tone;
            v->note = note;
            v->prior = _svm_cur.tone_prior;
            v->vag_id = _svm_cur.vag_idx;
            _SsVmDoAllocate();
            if (_svm_cur.vag_idx == 255)
                vmNoiseOn((unsigned char)_svm_cur.voice);
            else
                _SsVmKeyOnNow(count, note2pitch());
            result |= 1 << _svm_cur.voice;
        } else {
            result = -1;
        }
    }
    return result;
}

void _SsVmSeKeyOn(short vab_id, short prog, unsigned short note, long unused,
                  unsigned short voll, unsigned short volr)
{
    unsigned short vol, pan;

    if (voll == volr) {
        pan = 64;
        vol = voll;
    } else if (volr < voll) {
        vol = voll;
        pan = (volr * 64) / voll;
    } else {
        vol = volr;
        pan = 127 - (voll * 64) / volr;
    }
    _SsVmKeyOn(SEQ_SEP_SE, vab_id, prog, note, vol, pan);
}

void _SsVmSeKeyOff(short vab_id, short prog, unsigned short note)
{
    _SsVmKeyOff(SEQ_SEP_SE, vab_id, prog, note);
}

void KeyOnCheck(void)
{
}

/* UT_KEY */
short SsUtKeyOn(short vabId, short prog, short tone, short note, short fine, short voll, short volr)
{
    VagAtr *t;
    unsigned char voice;

    if (_snd_ev_flag == 1)
        return -1;
    _snd_ev_flag = 1;
    if (_SsVmVSetUp(vabId, prog) != 0) {
        _snd_ev_flag = 0;
        return -1;
    }
    _svm_cur.seq_sep_no = SEQ_SEP_SE;
    _svm_cur.note = note;
    _svm_cur.fine = fine;
    _svm_cur.tone = tone;
    if (voll == volr) {
        _svm_cur.pan = 64;
        _svm_cur.vol = voll;
    } else if (volr < voll) {
        _svm_cur.pan = (volr * 64) / voll;
        _svm_cur.vol = voll;
    } else {
        _svm_cur.vol = volr;
        _svm_cur.pan = 127 - (voll * 64) / volr;
    }
    _svm_cur.prog_mvol = _svm_pg[prog].mvol;
    _svm_cur.prog_mpan = _svm_pg[prog].mpan;
    _svm_cur.tones = _svm_pg[prog].tones;
    t = &_svm_tn[(short)((signed char)_svm_cur.tone + _svm_cur.prog_index * 16)];
    _svm_cur.tone_prior = t->prior;
    _svm_cur.vag_idx = t->vag;
    _svm_cur.tone_vol = t->vol;
    _svm_cur.tone_pan = t->pan;
    _svm_cur.tone_center = t->center;
    _svm_cur.tone_shift = t->shift;
    _svm_cur.tone_mode = t->mode;
    if (_svm_cur.vag_idx == 0) {
        _snd_ev_flag = 0;
        return -1;
    }
    voice = _SsVmAlloc();
    if (voice == (unsigned char)_SsVmMaxVoice) {
        _snd_ev_flag = 0;
        return -1;
    }
    _svm_cur.voice = voice;
    {
        SpuVmVoice *v = &_svm_voice[voice];
        v->seq_sep_no = SEQ_SEP_SE;
        v->vab_id = vabId;
        v->prog = prog;
        v->prog_index = _svm_cur.prog_index;
        v->vag_id = _svm_cur.vag_idx;
        v->note = note;
        v->keystat = 1;
        v->age = 0;
        v->tone = _svm_cur.tone;
    }
    _SsVmDoAllocate();
    if (_svm_cur.vag_idx == 255)
        vmNoiseOn(voice);
    else
        _SsVmKeyOnNow(1, note2pitch2(note, fine));
    _snd_ev_flag = 0;
    return voice;
}

/* As in 4.3, a voice whose vab, program, tone or note differ is keyed off all the same: only a
   noise voice that matches is turned off through vmNoiseOff instead. */
short SsUtKeyOff(short voice, short vabId, short prog, short tone, short note)
{
    SpuVmVoice *v;

    if (_snd_ev_flag == 1)
        return -1;
    _snd_ev_flag = 1;
    if ((unsigned short)voice >= 24) {
        _snd_ev_flag = 0;
        return -1;
    }
    v = &_svm_voice[voice];
    if (v->vab_id == vabId && v->prog == prog && v->tone == tone && v->note == note && v->vag_id == 255) {
        vmNoiseOff((unsigned char)voice);
    } else {
        _svm_cur.voice = voice;
        _SsVmKeyOffNow(0);
    }
    v->auto_pan = 0;
    v->auto_vol = 0;
    _snd_ev_flag = 0;
    return 0;
}
