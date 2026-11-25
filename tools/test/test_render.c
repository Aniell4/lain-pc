/* Draws real Lain cell models and sprites from the executable's own data through the game's
   graphics code (GTE, libgs, the C TMD routines, the software GPU) and dumps VRAM. */
#include <sys/types.h>
#include <stdio.h>
#include <libgte.h>
#include <libgpu.h>
#include <libgs.h>
#include "graphics.h"

void PsyX_Initialise(char *windowName, int screenWidth, int screenHeight, int fullscreen);
void PortGpuDumpVram(const char *path);
void PortGpuPresent(void);
extern GsRVIEW2 gView;

int main(void)
{
    static Model models[4];
    int i, f;
    GsSPRITE sp;
    GsIMAGE im;

    PsyX_Initialise("test", 640, 480, 0);
    InitGraphics();
    SetDispMask(1);
    for (i = 0; i < 16; i++)
        if (gCellTims[i])
            UploadTim(gCellTims[i]);
    for (i = 0; i < 4; i++) {
        SetModelTmd(gCellTmds[i == 1 ? 0 : i], &models[i]);
        LinkModelObjects(&models[i], WORLD);
        InitModelCoordinate(&models[i]);
        models[i].coord.coord.t[0] = gView.vrx + (i - 1) * 250 - 120;
        models[i].coord.coord.t[1] = gView.vry;
        models[i].coord.coord.t[2] = gView.vrz;
    }
    printf("view vp=(%ld,%ld,%ld) vr=(%ld,%ld,%ld)\n", gView.vpx, gView.vpy, gView.vpz, gView.vrx, gView.vry, gView.vrz);
    GsGetTimInfo(gCellTims[0] + 1, &im);
    printf("cell tim 0: mode %lu at (%d,%d) %dx%d clut (%d,%d)\n", im.pmode, im.px, im.py, im.pw, im.ph, im.cx, im.cy);
    for (f = 0; f < 4; f++) {
        BeginFrame();
        for (i = 0; i < 4; i++) {
            models[i].rot.vy = f * 200 + i * 300;
            models[i].rot.vx = 300;
            UpdateModelMatrix(&models[i]);
            SortModel(&models[i], gOt[gActiveBuffer]);
        }
        /* a sprite of the first cell icon */
        sp.attribute = (im.pmode & 3) << 24;
        sp.x = 10; sp.y = 10; sp.w = im.pw * (4 >> (im.pmode & 3)); sp.h = im.ph;
        if ((im.pmode & 3) == 2) sp.w = im.pw;
        sp.tpage = GetTPage(im.pmode & 3, 0, im.px, im.py);
        sp.u = (im.px & 63) * (4 >> (im.pmode & 3)); sp.v = im.py & 255;
        sp.cx = im.cx; sp.cy = im.cy;
        sp.r = sp.g = sp.b = 128;
        sp.mx = sp.my = 0; sp.scalex = sp.scaley = ONE; sp.rotate = 0;
        GsSortFastSprite(&sp, &gOt[gActiveBuffer], 0);
        if (f == 3) {
            u_long *t = (u_long *)gOt[gActiveBuffer].org;
            int k, n = 0;
            for (k = 0; k < (1 << gOt[gActiveBuffer].length) && n < 12; k++) {
                u_long *node = (u_long *)(t[k] & 0xffffff);
                while ((u_long)node != 0xffffff && n < 12) {
                    int len = *node >> 24, j;
                    if (node >= t && node < t + (1 << gOt[gActiveBuffer].length)) break;
                    printf("ot[%d] pkt %p len %d:", k, (void *)node, len);
                    for (j = 1; j <= len && j < 8; j++) printf(" %08lx", node[j]);
                    printf("\n");
                    n++;
                    node = (u_long *)(*node & 0xffffff);
                }
            }
            printf("ot org %p len %lu tag[0]=%08lx\n", (void *)t, gOt[gActiveBuffer].length, t[0]);
        }
        EndFrame();
    }
    PortGpuPresent();
    PortGpuDumpVram("/tmp/vram.ppm");
    printf("dumped\n");
    return 0;
}
