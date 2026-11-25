/* lain-pc's entry point: sets up PsyCross, the disc images and the CD audio, then runs the
   game's own main (src/main.c, renamed LainMain by patches/src/main.c.sed).

   usage: lain [Disc1.img] [Disc2.img]
          (or LAIN_DISC1 / LAIN_DISC2 in the environment; both raw MODE2/2352 images) */
#include <stdio.h>
#include <stdlib.h>

void PsyX_Initialise(char *windowName, int screenWidth, int screenHeight, int fullscreen);
int PortCdSetImages(const char *disc1, const char *disc2);
int PortXaInit(void);
void PortInstallVBlankHook(void);
int LainMain(void);

int main(int argc, char **argv)
{
    const char *d1 = argc > 1 ? argv[1] : getenv("LAIN_DISC1");
    const char *d2 = argc > 2 ? argv[2] : getenv("LAIN_DISC2");

    if (!d1) {
        fprintf(stderr, "usage: %s Disc1.img [Disc2.img]\n"
                        "  your own raw (MODE2/2352) images of Serial Experiments Lain\n", argv[0]);
        return 1;
    }
    if (!PortCdSetImages(d1, d2))
        return 1;
    PsyX_Initialise("Serial Experiments Lain", 960, 720, 0);
    if (!PortXaInit())
        fprintf(stderr, "lain-pc: no audio device for CD audio\n");
    PortInstallVBlankHook();
    return LainMain();
}
