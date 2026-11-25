/* Runs the game's own grid scene (no disc needed: nodes, cell models and textures are in the
   executable) and dumps the VRAM after some frames. */
#include <sys/types.h>
#include <stdio.h>
#include <libgte.h>
#include <libgpu.h>
#include <libgs.h>
#include "graphics.h"

void PsyX_Initialise(char *windowName, int screenWidth, int screenHeight, int fullscreen);
void PortGpuDumpVram(const char *path);
void InitGridScene(void);
void InitGridState(void);
void UpdateGridScene(void);

int main(int argc, char **argv)
{
    int f, frames = argc > 1 ? atoi(argv[1]) : 30;
    PsyX_Initialise("test", 640, 480, 0);
    InitGraphics();
    SetDispMask(1);
    InitGridScene();
    InitGridState();
    for (f = 0; f < frames; f++) {
        BeginFrame();
        UpdateGridScene();
        EndFrame();
    }
    PortGpuDumpVram("/tmp/grid.ppm");
    printf("dumped after %d frames\n", frames);
    return 0;
}
