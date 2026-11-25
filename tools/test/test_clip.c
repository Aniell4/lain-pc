/* Decodes every frame of a LAPKS.BIN clip with the port's NITR-BS decoder and software MDEC,
   writing frameNN.ppm (24-bit, unmasked) — for checking the decoders against the real data. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned long u_long;
void BuildSignedRunLevelCodes(const unsigned short *codes);
int UnpackNitrBsFrame(unsigned long *input, unsigned long *output);
void DecDCTReset(int mode);
void DecDCTin(u_long *buf, int mode);
void DecDCTout(u_long *buf, int size);
unsigned short gChromaQuant, gLumaQuant;
static unsigned short gRunLevelCodes[256] = {
#include "clip_rlc.inc"
};
struct ClipFrame { int offset; short x, y; int soundCue; };
struct ClipChunk { short width, height, lumaQuant, chromaQuant; int maskOffset; unsigned long bitstream[1]; };
static unsigned long sRunLevels[32768 * 4];
static unsigned long sColumn[2880];

int main(int argc, char **argv)
{
    FILE *f = fopen(argv[1], "rb");
    long n; unsigned char *data; int frames, i;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    data = malloc(n + 16); fread(data, 1, n, f); fclose(f);
    if (memcmp(data, "lapk", 4)) { fprintf(stderr, "not a lapk clip\n"); return 1; }
    BuildSignedRunLevelCodes(gRunLevelCodes);
    DecDCTReset(0);
    frames = *(int *)(data + 8);
    struct ClipFrame *fr = (struct ClipFrame *)(data + 12);
    unsigned char *base = (unsigned char *)(fr + frames);
    printf("%d frames\n", frames);
    for (i = 0; i < frames; i++) {
        struct ClipChunk *c = (struct ClipChunk *)(base + fr[i].offset);
        int w = c->width, h = c->height, x, y;
        unsigned char *img = calloc(w * h, 3);
        char name[64];
        gLumaQuant = c->lumaQuant; gChromaQuant = c->chromaQuant;
        printf("frame %d: %dx%d at (%d,%d) q=%d/%d codes=%lu\n", i, w, h, fr[i].x, fr[i].y,
               c->lumaQuant, c->chromaQuant, c->bitstream[0]);
        UnpackNitrBsFrame(c->bitstream, sRunLevels);
        DecDCTin(sRunLevels, 0);
        for (x = 0; x < w; x += 16) {
            DecDCTout(sColumn, h << 3);
            for (y = 0; y < h; y++) {
                int px;
                for (px = 0; px < 16 && x + px < w; px++) {
                    unsigned short v = ((unsigned short *)sColumn)[y * 16 + px];
                    unsigned char *p = img + (y * w + x + px) * 3;
                    p[0] = (v & 31) << 3; p[1] = ((v >> 5) & 31) << 3; p[2] = ((v >> 10) & 31) << 3;
                }
            }
        }
        snprintf(name, sizeof name, "frame%02d.ppm", i);
        f = fopen(name, "wb"); fprintf(f, "P6\n%d %d\n255\n", w, h); fwrite(img, 3, w * h, f); fclose(f);
        free(img);
    }
    return 0;
}
