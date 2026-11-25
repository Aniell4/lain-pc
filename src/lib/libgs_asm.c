/* libgs's assembly modules (GLOBAL, GS_010, GS_108, GS_124) rewritten in C for the PC port. */
#include <sys/types.h>
#include <stdio.h>
#include <libgte.h>
#include <libgpu.h>
#include <libgs.h>
#include "libgs_int.h"

/* GLOBAL */
u_long GsADIVZ = 0;
short GsADIVW = 1023;
short GsADIVH = 511;
PACKET *GsOUT_PACKET_P;
u_long GsMATE_C, GsLMODE, GsLIGNR, GsLIOFF, GsZOVER, GsBACKC, GsNDIV, GsTRATE, GsTON, GsDISPON;

/* GS_124 */
void GsSetWorkBase(PACKET *base)
{
    GsOUT_PACKET_P = base;
}

/* GS_108 */
void GsSetLightMode(int mode)
{
    switch (mode) {
    case 0:
        GsLIGHT_MODE = 0;
        break;
    case 1:
    case 2:
    case 3:
        GsLIGHT_MODE = mode;
        break;
    default:
        printf("not supported light mode %d\n", mode);
        break;
    }
}

/* GS_010 */
void GsSwapDispBuff(void)
{
    GsDISPENV.disp.x = PSDOFSX[PSDIDX];
    GsDISPENV.disp.y = PSDOFSY[PSDIDX];
    PutDispEnv(&GsDISPENV);
    SetDispMask(1);
    PSDCNT++;
    if (PSDCNT == 0)
        PSDCNT = 1;
    PSDIDX = PSDIDX == 0;
    GsSetDrawBuffClip();
    GsSetDrawBuffOffset();
}
