/* The CD-audio path of the PC port: XA-ADPCM decoding, playback, the CD volume and mix, and the
 * SPU's CD decode buffer with the IRQ the game arms on it.
 *
 *  - PortXaDecodeSector (called by the drive, port_cd.c) decodes one XA sector (4- or 8-bit,
 *    mono or stereo, 37.8 or 18.9 kHz) into a ring of 44.1 kHz stereo samples.
 *  - An SDL audio device plays the ring, at the CD volume the game set (SpuSetCommonAttr).
 *  - As it plays, the samples go into a model of the SPU's decode buffer (512 samples a channel,
 *    CD left at 0x000, CD right at 0x400 of SPU RAM). When the write position passes the IRQ
 *    address (SpuSetIRQAddr; 0x100/0x200 for the media player), the IRQ callback runs at the
 *    next vertical blank (port_misc.c's hook), and SpuReadDecodedData copies the buffer out. */
#include <sys/types.h>
#include <string.h>
#include <SDL.h>
#include <libspu.h>

extern SDL_mutex *g_intrMutex;
extern void (*gPortCdVBlank)(void);

#define OUT_RATE 44100
#define RING 65536 /* stereo frames */

static SDL_AudioDeviceID sDev;
static SDL_mutex *sLock;
static short sRing[RING][2];
static unsigned sHead, sTail; /* frames written / played */
static double sResamplePos;
static int sPrev[2][2];       /* the ADPCM filter history per channel */

static struct {
    int cd_vol_l, cd_vol_r;   /* 0..0x7fff */
    int cd_mix;
    int mvol_l, mvol_r;
} V = {0x7fff, 0x7fff, 1, 0x3fff, 0x3fff};

/* the SPU's CD decode buffer and its IRQ */
static short sDecoded[2][512];
static unsigned sDecodedPos;  /* samples written, mod 512 */
static int sIrqOn;
static unsigned sIrqAddr;
static SpuIRQCallbackProc sIrqCallback;
static volatile int sIrqDue;

static const int K0[4] = {0, 60, 115, 98};
static const int K1[4] = {0, 0, -52, -55};

static void push_frame(int l, int r)
{
    SDL_LockMutex(sLock);
    if (sHead - sTail < RING) {
        sRing[sHead % RING][0] = (short)l;
        sRing[sHead % RING][1] = (short)r;
        sHead++;
    }
    SDL_UnlockMutex(sLock);
}

static int clamp16(int v)
{
    return v < -32768 ? -32768 : v > 32767 ? 32767 : v;
}

void PortXaReset(void)
{
    memset(sPrev, 0, sizeof sPrev);
    sResamplePos = 0;
}

void PortXaDecodeSector(const unsigned char *raw)
{
    const unsigned char *sub = raw + 16, *data = raw + 24;
    int coding = sub[3];
    int stereo = (coding & 3) == 1;
    int rate = ((coding >> 2) & 3) ? 18900 : 37800;
    int bits8 = ((coding >> 4) & 3) == 1;
    static short pcm[2][4032];
    int n[2] = {0, 0};
    int g, u, j;

    for (g = 0; g < 18; g++) {
        const unsigned char *grp = data + g * 128;
        int units = bits8 ? 4 : 8;
        for (u = 0; u < units; u++) {
            int param = grp[4 + u];
            int shift = param & 0xf, filter = (param >> 4) & 3;
            int ch = stereo ? (u & 1) : 0;
            if (shift > 12)
                shift = 9;
            for (j = 0; j < 28; j++) {
                int t, s;
                if (bits8) {
                    t = (signed char)grp[16 + j * 4 + u] << 8;
                } else {
                    int byte = grp[16 + j * 4 + (u >> 1)];
                    int nib = (u & 1) ? byte >> 4 : byte & 0xf;
                    t = (short)(nib << 12);
                }
                s = (t >> shift) + ((sPrev[ch][0] * K0[filter] + sPrev[ch][1] * K1[filter] + 32) >> 6);
                s = clamp16(s);
                sPrev[ch][1] = sPrev[ch][0];
                sPrev[ch][0] = s;
                pcm[ch][n[ch]++] = (short)s;
            }
        }
    }

    /* resample to 44.1 kHz stereo */
    {
        int frames = stereo ? n[0] : n[0];
        double step = (double)rate / OUT_RATE;
        while (sResamplePos < frames - 1) {
            int i = (int)sResamplePos;
            double f = sResamplePos - i;
            int l = (int)(pcm[0][i] * (1 - f) + pcm[0][i + 1] * f);
            int r = stereo ? (int)(pcm[1][i] * (1 - f) + pcm[1][i + 1] * f) : l;
            push_frame(l, r);
            sResamplePos += step;
        }
        sResamplePos -= frames - 1;
    }
}

static void audio_cb(void *user, Uint8 *stream, int len)
{
    short *out = (short *)stream;
    int frames = len / 4, i;

    SDL_LockMutex(sLock);
    for (i = 0; i < frames; i++) {
        int l = 0, r = 0;
        if (sTail < sHead) {
            l = sRing[sTail % RING][0];
            r = sRing[sTail % RING][1];
            sTail++;
        }
        /* the decode buffer sees the CD input before the CD volume */
        sDecoded[0][sDecodedPos] = (short)l;
        sDecoded[1][sDecodedPos] = (short)r;
        if (sIrqOn && sIrqCallback && sDecodedPos == ((sIrqAddr >> 1) & 511))
            sIrqDue = 1;
        sDecodedPos = (sDecodedPos + 1) & 511;
        if (!V.cd_mix) {
            l = r = 0;
        }
        l = l * V.cd_vol_l / 0x7fff;
        r = r * V.cd_vol_r / 0x7fff;
        out[i * 2] = (short)clamp16(l);
        out[i * 2 + 1] = (short)clamp16(r);
    }
    SDL_UnlockMutex(sLock);
}

/* runs at each vertical blank, with g_intrMutex held */
static void vblank(void)
{
    if (sIrqDue) {
        sIrqDue = 0;
        if (sIrqOn && sIrqCallback)
            sIrqCallback();
    }
}

int PortXaInit(void)
{
    SDL_AudioSpec want, have;
    sLock = SDL_CreateMutex();
    gPortCdVBlank = vblank;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
        return 0;
    memset(&want, 0, sizeof want);
    want.freq = OUT_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = audio_cb;
    sDev = SDL_OpenAudioDevice(0, 0, &want, &have, 0);
    if (!sDev)
        return 0;
    SDL_PauseAudioDevice(sDev, 0);
    return 1;
}

/* ---- the SPU calls PsyCross leaves unimplemented ---- */
void SpuSetCommonAttr(SpuCommonAttr *attr)
{
    if (attr->mask & SPU_COMMON_MVOLL)
        V.mvol_l = attr->mvol.left;
    if (attr->mask & SPU_COMMON_MVOLR)
        V.mvol_r = attr->mvol.right;
    if (attr->mask & SPU_COMMON_CDVOLL)
        V.cd_vol_l = attr->cd.volume.left < 0 ? 0 : attr->cd.volume.left;
    if (attr->mask & SPU_COMMON_CDVOLR)
        V.cd_vol_r = attr->cd.volume.right < 0 ? 0 : attr->cd.volume.right;
    if (attr->mask & SPU_COMMON_CDMIX)
        V.cd_mix = attr->cd.mix == SPU_ON;
}

void SpuSetCommonCDVolume(short cd_left, short cd_right)
{
    V.cd_vol_l = cd_left < 0 ? 0 : cd_left;
    V.cd_vol_r = cd_right < 0 ? 0 : cd_right;
}

void SpuSetCommonCDMix(int cd_mix)
{
    V.cd_mix = cd_mix == SPU_ON;
}

int SpuSetIRQ(int on_off)
{
    sIrqOn = on_off == SPU_ON;
    if (!sIrqOn)
        sIrqDue = 0;
    return on_off;
}

unsigned int SpuSetIRQAddr(unsigned int x)
{
    sIrqAddr = x;
    return x;
}

SpuIRQCallbackProc SpuSetIRQCallback(SpuIRQCallbackProc f)
{
    SpuIRQCallbackProc old = sIrqCallback;
    sIrqCallback = f;
    return old;
}

int SpuReadDecodedData(SpuDecodedData *d, int flag)
{
    SDL_LockMutex(sLock);
    memcpy(d->cd_left, sDecoded[0], sizeof d->cd_left);
    memcpy(d->cd_right, sDecoded[1], sizeof d->cd_right);
    SDL_UnlockMutex(sLock);
    return flag;
}

/* the drive pauses or seeks: what was queued stops at once, as the CD input would */
void PortXaFlush(void)
{
    SDL_LockMutex(sLock);
    sTail = sHead;
    SDL_UnlockMutex(sLock);
    PortXaReset();
}
