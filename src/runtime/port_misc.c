/* Small pieces of Sony's libraries that PsyCross lacks, for the PC port. */
#include <sys/types.h>
#include <string.h>
#include <SDL.h>
#include <libgte.h>
#include <libgpu.h>
#include <libspu.h>
#include <inline_c.h>

/* ---- libapi: critical sections and interrupt callbacks ----
   On the console these mask interrupts. Here "interrupts" are PsyCross's vertical-blank thread,
   which holds g_intrMutex while it runs handlers; SDL mutexes are recursive. */
extern SDL_mutex *g_intrMutex;
extern void (*PsyX_ExtraVBlankHook)(void);

static int sCriticalDepth;

int EnterCriticalSection(void)
{
    if (g_intrMutex)
        SDL_LockMutex(g_intrMutex);
    sCriticalDepth++;
    return 1;
}

void ExitCriticalSection(void)
{
    if (sCriticalDepth > 0) {
        sCriticalDepth--;
        if (g_intrMutex)
            SDL_UnlockMutex(g_intrMutex);
    }
}

#define PORT_IRQ_VBLANK 0
static void (*sVBlankHandlers[4])(void);
void (*gPortCdVBlank)(void); /* the CD layer's per-vblank step (src/runtime/port_cd.c) */

static void RunExtraVBlank(void)
{
    int i;
    for (i = 0; i < 4; i++)
        if (sVBlankHandlers[i])
            sVBlankHandlers[i]();
    if (gPortCdVBlank)
        gPortCdVBlank();
}

/* Root counter 2's interrupt, LIBSND's sequencer tick in SS_TICK240 (4,233,600 Hz / 17,640).
   PsyCross's root counters raise no interrupts, so a thread fires the handler at the rate
   SetRCnt programmed. */
#define PORT_IRQ_RCNT2 6
#define RCNT_CLOCK 4233600.0
static void (*volatile sRcnt2Handler)(void);
static volatile unsigned sRcnt2Target = 17640;
static SDL_Thread *sRcnt2Thread;

static int rcnt2_thread(void *unused)
{
    Uint64 freq = SDL_GetPerformanceFrequency();
    Uint64 next = SDL_GetPerformanceCounter();
    for (;;) {
        Uint64 period = (Uint64)(freq * (sRcnt2Target / RCNT_CLOCK));
        Uint64 now;
        next += period;
        now = SDL_GetPerformanceCounter();
        if (now < next) {
            Uint64 ms = (next - now) * 1000 / freq;
            if (ms > 1)
                SDL_Delay((Uint32)(ms - 1));
            while (SDL_GetPerformanceCounter() < next)
                ;
        } else if (now - next > freq / 10) {
            next = now; /* after a stall, don't fire a burst to catch up */
        }
        if (sRcnt2Handler && g_intrMutex) {
            SDL_LockMutex(g_intrMutex);
            if (sRcnt2Handler)
                sRcnt2Handler();
            SDL_UnlockMutex(g_intrMutex);
        }
    }
    return 0;
}

int SetRCnt(int spec, unsigned short target, int mode)
{
    if ((spec & 0xffff) == 2 && target)
        sRcnt2Target = target;
    return 1;
}

int ResetRCnt(int spec) { return 1; }

/* LIBETC's InterruptCallback: the vertical blank and root counter 2 (LIBSND's ticks). */
void *InterruptCallback(int irq, void (*func)(void))
{
    void *old = 0;
    PsyX_ExtraVBlankHook = RunExtraVBlank;
    if (irq == PORT_IRQ_VBLANK) {
        old = (void *)sVBlankHandlers[0];
        sVBlankHandlers[0] = func;
    } else if (irq == PORT_IRQ_RCNT2) {
        old = (void *)sRcnt2Handler;
        sRcnt2Handler = func;
        if (!sRcnt2Thread)
            sRcnt2Thread = SDL_CreateThread(rcnt2_thread, "rcnt2", 0);
    }
    return old;
}

void PortInstallVBlankHook(void)
{
    PsyX_ExtraVBlankHook = RunExtraVBlank;
}

/* ---- libgpu: TIM parsing (gpu/tmd.c's OpenTIM/ReadTIM) ---- */
static u_long *sTim;

int OpenTIM(u_long *addr)
{
    sTim = addr;
    return 0;
}

TIM_IMAGE *ReadTIM(TIM_IMAGE *image)
{
    u_long *addr = sTim;
    int clutWords = 0, pixelWords;

    if (*addr++ != 0x10)
        return 0;
    image->mode = *addr++;
    if (image->mode & 8) {
        clutWords = *addr / 4;
        image->crect = (RECT *)(addr + 1);
        image->caddr = (u_int *)(addr + 3);
        addr += clutWords;
    } else {
        image->crect = 0;
        image->caddr = 0;
    }
    pixelWords = *addr / 4;
    image->prect = (RECT *)(addr + 1);
    image->paddr = (u_int *)(addr + 3);
    sTim += 2 + clutWords + pixelWords;
    return image;
}

/* ---- libgte ---- */
MATRIX *TransposeMatrix(MATRIX *m0, MATRIX *m1)
{
    int i, j;
    MATRIX t = *m0;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            m1->m[i][j] = t.m[j][i];
    return m1;
}

long ReadGeomScreen(void)
{
    return CFC2(26); /* H */
}

/* rmat_01.s: the same rotation RotMatrix makes, through the GTE. */
MATRIX *RotMatrix_gte(SVECTOR *r, MATRIX *m)
{
    return RotMatrix(r, m);
}

/* ---- libspu pieces PsyCross lacks ---- */
static int sSpuInTransfer;

void _spu_setInTransfer(int flag)
{
    sSpuInTransfer = flag;
}

int _spu_getInTransfer(void)
{
    return sSpuInTransfer;
}

/* LIBSND reads a voice's envelope to find voices that have gone quiet. PsyCross plays a voice
   through OpenAL without an envelope; report full while it sounds and 0 once it has stopped. */
void SpuGetVoiceEnvelope(int voice, short *envx)
{
    *envx = SpuGetKeyStatus(1u << voice) == SPU_ON ? 0x7fff : 0;
}

/* The noise generator: not emulated by PsyCross yet (TODO with a software SPU). */
int SpuSetNoiseClock(int clock)
{
    return clock;
}

unsigned int SpuSetNoiseVoice(int on_off, unsigned int voice_bit)
{
    return 0;
}
