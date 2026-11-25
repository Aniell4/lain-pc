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
 * LAIN_SPEED scales the result (1.0 by default; 0.5 = twice the work fits a frame, faster). */
#include <stdlib.h>

static double sCostUs;
static double sScale = -1;

void PortCost(double us)
{
    sCostUs += us;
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
    fields = sCostUs * sScale / 16683.0;
    sCostUs = 0;
    n = (int)fields;
    if (n < fields)
        n++;
    if (n < 1)
        n = 1;
    if (n > 30)
        n = 30;
    return n;
}
