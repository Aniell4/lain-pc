/* Runs the game's own grid scene (no disc needed: nodes, cell models and textures are in the
   executable) and dumps the VRAM after some frames. */
#include <sys/types.h>
#include <stdio.h>
#include <libgte.h>
#include <libgpu.h>
#include <libgs.h>
#include "graphics.h"
#include "lapks_player.h"
#include "grid_nodes.h"

void PsyX_Initialise(char *windowName, int screenWidth, int screenHeight, int fullscreen);
void PortGpuDumpVram(const char *path);
void InitGridScene(void);
void InitGridState(void);
void UpdateGridScene(void);
void BuildNodeGrid(void);

int main(int argc, char **argv)
{
    int f, frames = argc > 1 ? atoi(argv[1]) : 30;
    PsyX_Initialise("test", 640, 480, 0);
    InitGraphics();
    SetDispMask(1);
    InitGridScene();
    InitGridState();
    BuildNodeGrid();
    for (f = 0; f < frames; f++) {
        BeginFrame();
        UpdateGridScene();
        EndFrame();
    }
    if (getenv("OPAQUE")) {
        extern Model gCellModels[];
        int i;
        for (i = 0; i < 101; i++)
            gCellModels[i].object.attribute &= ~0x70000000;
        BeginFrame();
        UpdateGridScene();
        EndFrame();
        BeginFrame();
        UpdateGridScene();
        EndFrame();
    }
    {
        int c, shown = 0;
        extern Model gCellModels[];
        printf("grid level %d\n", gGridLevel);
        for (c = 0; c < 24; c++) {
            GridCell *g = &gGridCells[gGridLevel][c];
            if (g->nodeIndex == -1) continue;
            shown++;
            if (shown <= 6) {
                Model *m = &gCellModels[g->modelIndex + 1];
                printf("cell %2d node %4d slot %d screen (%d,%d) attr %08lx t=(%ld,%ld,%ld) objs %lu\n", c, g->nodeIndex,
                       g->modelIndex, g->screenX, g->screenY, m->object.attribute,
                       m->coord.coord.t[0], m->coord.coord.t[1], m->coord.coord.t[2], m->objectCount);
            }
        }
        printf("%d cells on this level\n", shown);
        for (c = 0; c < 24; c++) {
            GridCell *g = &gGridCells[gGridLevel][c];
            MATRIX lw, ls;
            Model *m;
            struct TMD_STRUCT *o;
            SVECTOR *v;
            long sxy, p, flag;
            int k;
            if (g->nodeIndex == -1) continue;
            m = &gCellModels[g->modelIndex + 1];
            GsGetLws(m->object.coord2, &lw, &ls);
            printf("ls t=(%ld,%ld,%ld) m0=(%d,%d,%d)\n", ls.t[0], ls.t[1], ls.t[2], ls.m[0][0], ls.m[0][1], ls.m[0][2]);
            GsSetLsMatrix(&ls);
            o = m->objects;
            printf("tmd obj: vert %p n %lu scale %ld\n", (void *)o->vertop, o->vern, (long)o->scale);
            v = (SVECTOR *)o->vertop;
            for (k = 0; k < 4 && k < (int)o->vern; k++) {
                long z = RotTransPers(&v[k], &sxy, &p, &flag);
                printf("  v%d (%d,%d,%d) -> sxy (%d,%d) z %ld flag %08lx\n", k, v[k].vx, v[k].vy, v[k].vz,
                       (short)sxy, (short)(sxy >> 16), z, flag);
            }
            break;
        }
    }
    {
        extern unsigned long gTmdStats[5];
        printf("polys drawn %lu, rejected: flag %lu, backface %lu, quad flag %lu, last flag %08lx\n",
               gTmdStats[0], gTmdStats[1], gTmdStats[2], gTmdStats[3], gTmdStats[4]);
    }
    PortGpuDumpVram("/tmp/grid.ppm");
    printf("dumped after %d frames\n", frames);
    return 0;
}
