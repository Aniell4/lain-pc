/* libsnd.h for the PC port: Sony's sound library, re-declared from its documented API.
   The library itself is the decompiled source in src/lib/snd. */
#ifndef _LIBSND_H_
#define _LIBSND_H_

#include <sys/types.h>

#define SS_SEQ_TABSIZ   176

#define SSPLAY_INFINITY 0
#define SSPLAY_PAUSE    0
#define SSPLAY_PLAY     1

#define SS_NOTICK       0x1000
#define SS_NOTICK0      0
#define SS_TICK60       1
#define SS_TICK240      2
#define SS_TICK120      3
#define SS_TICK50       4
#define SS_TICKVSYNC    5
#define SS_TICKMODE_MAX 6

#define SS_WAIT_COMPLETED 1
#define SS_IMEDIATE     0

#define SS_SERIAL_A     0
#define SS_SERIAL_B     1
#define SS_MIX          0
#define SS_REV          1
#define SS_SON          1
#define SS_SOFF         0

#define SS_REV_TYPE_OFF      0
#define SS_REV_TYPE_ROOM     1
#define SS_REV_TYPE_STUDIO_A 2
#define SS_REV_TYPE_STUDIO_B 3
#define SS_REV_TYPE_STUDIO_C 4
#define SS_REV_TYPE_HALL     5
#define SS_REV_TYPE_SPACE    6
#define SS_REV_TYPE_ECHO     7
#define SS_REV_TYPE_DELAY    8
#define SS_REV_TYPE_PIPE     9

/* SsFCALL.control indices */
#define CC_NUMBER     0
#define CC_BANKCHANGE 1
#define CC_DATAENTRY  2
#define CC_MAINVOL    3
#define CC_PANPOT     4
#define CC_EXPRESSION 5
#define CC_DAMPER     6
#define CC_NRPN1      7
#define CC_NRPN2      8
#define CC_RPN1       9
#define CC_RPN2       10
#define CC_EXTERNAL   11
#define CC_RESETALL   12

/* NRPN data entry (SsFCALL.ccentry) indices: the NRPN LSB of the score. */
#define DE_PRIORITY    0
#define DE_MODE        1
#define DE_LIMITL      2
#define DE_LIMITH      3
#define DE_ADSR_AR_L   4
#define DE_ADSR_AR_E   5
#define DE_ADSR_DR     6
#define DE_ADSR_SL     7
#define DE_ADSR_SR_L   8
#define DE_ADSR_SR_E   9
#define DE_ADSR_RR_L   10
#define DE_ADSR_RR_E   11
#define DE_ADSR_SR     12
#define DE_VIB_TIME    13
#define DE_PORTA_DEPTH 14
#define DE_REV_TYPE    15
#define DE_REV_DEPTH   16
#define DE_ECHO_FB     17
#define DE_ECHO_DELAY  18
#define DE_DELAY       19

typedef struct VabHdr {
    long form;
    long ver;
    long id;
    unsigned long fsize;
    unsigned short reserved0;
    unsigned short ps;
    unsigned short ts;
    unsigned short vs;
    unsigned char mvol;
    unsigned char pan;
    unsigned char attr1;
    unsigned char attr2;
    unsigned long reserved1;
} VabHdr;

typedef struct ProgAtr {
    unsigned char tones;
    unsigned char mvol;
    unsigned char prior;
    unsigned char mode;
    unsigned char mpan;
    char reserved0;
    short attr;
    unsigned long reserved1;
    unsigned long reserved2;
} ProgAtr;

typedef struct VagAtr {
    unsigned char prior;
    unsigned char mode;
    unsigned char vol;
    unsigned char pan;
    unsigned char center;
    unsigned char shift;
    unsigned char min;
    unsigned char max;
    unsigned char vibW;
    unsigned char vibT;
    unsigned char porW;
    unsigned char porT;
    unsigned char pbmin;
    unsigned char pbmax;
    unsigned char reserved1;
    unsigned char reserved2;
    unsigned short adsr1;
    unsigned short adsr2;
    short prog;
    short vag;
    short reserved[4];
} VagAtr;

typedef struct {
    unsigned short left;
    unsigned short right;
} SndVolume;

typedef struct {
    short left;
    short right;
} SndVolume2;

typedef void (*SsMarkCallbackProc)(short, short, short);

typedef struct {
    void (*noteon)();
    void (*programchange)();
    void (*pitchbend)();
    void (*metaevent)();
    void (*control[13])();
    void (*ccentry[20])();
} _SsFCALL;

extern _SsFCALL SsFCALL;

/* Handlers installed in SsFCALL. */
void _SsContBankChange(short sep_no, short seq_no);
void _SsContDamper(short sep_no, short seq_no, unsigned char value);
void _SsContDataEntry(short sep_no, short seq_no, unsigned char value);
void _SsContExpression(short sep_no, short seq_no, unsigned char expression);
void _SsContExternal(short sep_no, short seq_no, unsigned char depth);
void _SsContMainVol(short sep_no, short seq_no, unsigned char volume);
void _SsContNrpn1(short sep_no, short seq_no, unsigned char value);
void _SsContNrpn2(short sep_no, short seq_no, unsigned char value);
void _SsContPanpot(short sep_no, short seq_no, unsigned char pan);
void _SsContResetAll(short sep_no, short seq_no);
void _SsContRpn1(short sep_no, short seq_no, unsigned char value);
void _SsContRpn2(short sep_no, short seq_no, unsigned char value);
void _SsNoteOn(short sep_no, short seq_no, unsigned char note, unsigned char velocity);
void _SsSetControlChange(short sep_no, short seq_no, unsigned char control);
void _SsSetPitchBend(short sep_no, short seq_no);
void _SsSetProgramChange(short sep_no, short seq_no, unsigned char program);
void _SsSetNrpnVabAttr0(short vab, short prog, short tone, VagAtr attr, short nrpn_lsb, unsigned char value);
void _SsSetNrpnVabAttr1(short vab, short prog, short tone, VagAtr attr, short seq, unsigned char value);
void _SsSetNrpnVabAttr2(short vab, short prog, short tone, VagAtr attr, short nrpn_lsb, unsigned char value);
void _SsSetNrpnVabAttr3(short vab, short prog, short tone, VagAtr attr, short nrpn_lsb, unsigned char value);
void _SsSetNrpnVabAttr4(short vab, short prog, short tone, VagAtr attr, short nrpn_lsb, unsigned char value);
void _SsSetNrpnVabAttr5(short vab, short prog, short tone, VagAtr attr, short nrpn_lsb, unsigned char value);
void _SsSetNrpnVabAttr6(short vab, short prog, short tone, VagAtr attr, short nrpn_lsb, unsigned char value);
void _SsSetNrpnVabAttr7(short vab, short prog, short tone, VagAtr attr, short nrpn_lsb, unsigned char value);
void _SsSetNrpnVabAttr8(short vab, short prog, short tone, VagAtr attr, short nrpn_lsb, unsigned char value);
void _SsSetNrpnVabAttr9(short vab, short prog, short tone, VagAtr attr, short nrpn_lsb, unsigned char value);
void _SsSetNrpnVabAttr10(short vab, short prog, short tone, VagAtr attr, short seq, unsigned char value);
void _SsSetNrpnVabAttr11(short vab, short prog, short tone, VagAtr attr, short seq, unsigned char value);
void _SsSetNrpnVabAttr12(short vab, short prog, short tone, VagAtr attr, short nrpn_lsb, unsigned char value);
void _SsSetNrpnVabAttr13(short vab, short prog, short tone, VagAtr attr, short nrpn_lsb, unsigned char value);
void _SsSetNrpnVabAttr14(short vab, short prog, short tone, VagAtr attr, short seq, unsigned char value);
void _SsSetNrpnVabAttr15(short vab, short prog, short tone, VagAtr attr, short seq, unsigned char value);
void _SsSetNrpnVabAttr16(short vab, short prog, short tone, VagAtr attr, short nrpn_lsb, unsigned char value);
void _SsSetNrpnVabAttr17(short vab, short prog, short tone, VagAtr attr, short nrpn_lsb, unsigned char value);
void _SsSetNrpnVabAttr18(short vab, short prog, short tone, VagAtr attr, short nrpn_lsb, unsigned char value);
void _SsSetNrpnVabAttr19(short vab, short prog, short tone, VagAtr attr, short nrpn_lsb, unsigned char value);
void _SsGetMetaEvent(short sep_no, short seq_no, unsigned char type);


void SsInit(void);
void SsQuit(void);
void SsStart(void);
void SsStart2(void);
void SsEnd(void);
void SsSetTableSize(char *table, short s_max, short t_max);
void SsSetTickMode(long tick_mode);
void SsSeqCalledTbyT(void);
void SsSetMVol(short voll, short volr);
char SsSetReservedVoice(char voices);
void SsSetMono(void);
void SsSetStereo(void);
void SsSetSerialAttr(char s_num, char attr, char mode);
void SsSetSerialVol(char s_num, short voll, short volr);
short SsVabOpenHead(unsigned char *addr, short vabid);
short SsVabOpenHeadSticky(unsigned char *addr, short vabid, unsigned long sbaddr);
short SsVabFakeHead(unsigned char *addr, short vabid, unsigned long sbaddr);
short SsVabTransBody(unsigned char *addr, short vabid);
short SsVabTransCompleted(short immediateFlag);
void SsVabClose(short vab_id);
short SsSeqOpen(unsigned long *addr, short vab_id);
void SsSeqClose(short seq_access_num);
void SsSeqPlay(short seq_access_num, char play_mode, short l_count);
void SsSeqStop(short seq_access_num);
void SsSeqSetVol(short seq_access_num, short voll, short volr);
void SsSeqGetVol(short access_num, short seq_num, short *voll, short *volr);
void SsSeqSetCrescendo(short seq_access_num, short vol, long v_time);
void SsSeqSetDecrescendo(short seq_access_num, short vol, long v_time);
void SsSepPlay(short sep_access_num, short seq_num, char play_mode, short l_count);
void SsSepStop(short sep_access_num, short seq_num);
void SsSepSetVol(short sep_access_num, short seq_num, short voll, short volr);
void SsSepSetCrescendo(short sep_access_num, short seq_num, short vol, long v_time);
void SsSepSetDecrescendo(short sep_access_num, short seq_num, short vol, long v_time);
short SsUtKeyOn(short vabId, short prog, short tone, short note, short fine, short voll, short volr);
short SsUtKeyOff(short voice, short vabId, short prog, short tone, short note);
short SsUtKeyOnV(short voice, short vabId, short prog, short tone, short note, short fine, short voll, short volr);
short SsUtKeyOffV(short voice);
short SsUtSetVVol(short vc, short voll, short volr);
short SsUtGetVVol(short vc, short *voll, short *volr);
short SsUtSetDetVVol(short vc, short voll, short volr);
short SsUtGetDetVVol(short vc, short *voll, short *volr);
void SsUtReverbOn(void);
void SsUtReverbOff(void);
short SsUtSetReverbType(short type);
short SsUtGetReverbType(void);
void SsUtSetReverbDepth(short ldepth, short rdepth);
void SsUtSetReverbFeedback(short feedback);
void SsUtSetReverbDelay(short delay);
short SsUtGetProgAtr(short vabId, short progNum, ProgAtr *progatrptr);
short SsUtGetVagAtr(short vabId, short progNum, short toneNum, VagAtr *vagatrptr);
short SsUtSetVagAtr(short vabId, short progNum, short toneNum, VagAtr *vagatrptr);
unsigned short SsPitchFromNote(short note, short fine, unsigned char center, unsigned char shift);

#endif
