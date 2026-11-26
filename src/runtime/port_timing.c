/* PlayStation frame timing for the PC port.
 *
 * Lain keeps no clock (docs/systems/frame.md): a frame lasts as many vertical blanks as its work
 * takes, and its swap waits for the next one. On a PC that work is instant, so every screen would
 * run at the full 60 frames a second. Here each costly operation charges what it took on the
 * console, and VSync waits as many blanks as the frame's work would have filled:
 *
 *   NITR-BS bitstream decoding (the R3000, in software)   ~1.5 us a code
 *   MDEC, a 16x16 macroblock                               ~100 us
 *   the clip mask the program applies to 15-bit frames     ~150 us a macroblock
 *   GTE transform, lighting and packet of a polygon        ~5 us
 *   GPU, a pixel drawn                                     ~0.05 us
 *
 * A movie's MDEC decodes one frame while the R3000 unpacks the next, so a frame pays the longer of
 * the two (PortCostMdec, PortCostUnpack), not their sum.
 *
 * LAIN_SPEED scales the result (1.0 by default; 0.5 = twice the work fits a frame, faster). */
#include <stdlib.h>
#include <stdio.h>

static double sCostUs;
static double sScale = -1;
static int sTrace = -1; /* LAIN_TIMING=1: print the frames' costs every 2 seconds */
static double sTraceSum, sTraceMax;
static int sTraceFrames, sTraceFields;

static double sMdecUs, sUnpackUs;

void PortCost(double us)
{
    sCostUs += us;
}

void PortCostMdec(double us)
{
    sMdecUs += us;
}

void PortCostUnpack(double us)
{
    sUnpackUs += us;
}

/* The vertical blanks the frame just ended took on the console, at least one. */
int PortFrameVBlanks(void)
{
    double fields;
    int n;
    if (sScale < 0) {
        const char *s = getenv("LAIN_SPEED");
        sScale = s ? atof(s) : 1.0;
        if (sScale < 0)
            sScale = 0;
    }
    if (sTrace < 0)
        sTrace = getenv("LAIN_TIMING") != NULL;
    sCostUs += sMdecUs > sUnpackUs ? sMdecUs : sUnpackUs;
    sMdecUs = sUnpackUs = 0;
    fields = sCostUs * sScale / 16683.0;
    n = (int)fields;
    if (n < fields)
        n++;
    if (n < 1)
        n = 1;
    if (n > 30)
        n = 30;
    if (sTrace) {
        sTraceSum += sCostUs;
        if (sCostUs > sTraceMax)
            sTraceMax = sCostUs;
        sTraceFrames++;
        sTraceFields += n;
        if (sTraceFields >= 120) {
            fprintf(stderr, "[timing] %d frames in %d fields, cost avg %.0f us max %.0f us\n", sTraceFrames,
                    sTraceFields, sTraceSum / sTraceFrames, sTraceMax);
            sTraceSum = sTraceMax = 0;
            sTraceFrames = sTraceFields = 0;
        }
    }
    sCostUs = 0;
    return n;
}
