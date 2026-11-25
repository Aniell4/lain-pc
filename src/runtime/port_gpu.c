/* A software PlayStation GPU for the PC port, in place of PsyCross's OpenGL renderer.
 *
 * Everything the game draws goes into a 1024x512 VRAM of 15-bit pixels, as on the console:
 * ordering tables are walked (DrawOTag), each GP0 command rasterised (polygons flat, Gouraud,
 * textured 4/8/15-bit through CLUTs, sprites and tiles, lines, fills, VRAM copies, draw-mode
 * commands), with the drawing area, offset, texture window, the four semi-transparency modes and
 * the mask bit. LoadImage, StoreImage, MoveImage and ClearImage act on that VRAM directly.
 * The window shows the display area of VRAM (15- or 24-bit, PutDispEnv), scanned out at each
 * vertical-blank wait (PortGpuPresent, from VSync). */
#include <sys/types.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <SDL.h>
#include <libgte.h>
#include <libgpu.h>

#define VW 1024
#define VH 512

static unsigned short vram[VH][VW];

/* ---- state ---- */
DRAWENV activeDrawEnv;
DISPENV activeDispEnv;

static struct {
    int clip_x0, clip_y0, clip_x1, clip_y1; /* inclusive */
    int ofs_x, ofs_y;
    int tx, ty, abr, tp, dither;            /* E1 */
    int tw_mask_x, tw_mask_y, tw_off_x, tw_off_y; /* E2, in 8-texel units */
    int set_mask, check_mask;               /* E6 */
    int disp_on;
} G;

static void set_tpage(unsigned v)
{
    G.tx = (v & 0xf) * 64;
    G.ty = ((v >> 4) & 1) * 256;
    G.abr = (v >> 5) & 3;
    G.tp = (v >> 7) & 3;
    G.dither = (v >> 9) & 1;
}

/* ---- pixels ---- */
static inline unsigned short blend(unsigned short bg, unsigned short fg, int mode)
{
    int br = bg & 31, bgg = (bg >> 5) & 31, bb = (bg >> 10) & 31;
    int fr = fg & 31, fgg = (fg >> 5) & 31, fb = (fg >> 10) & 31;
    int r, g, b;
    switch (mode) {
    case 0: r = (br + fr) >> 1; g = (bgg + fgg) >> 1; b = (bb + fb) >> 1; break;
    case 1: r = br + fr; g = bgg + fgg; b = bb + fb; break;
    case 2: r = br - fr; g = bgg - fgg; b = bb - fb; break;
    default: r = br + (fr >> 2); g = bgg + (fgg >> 2); b = bb + (fb >> 2); break;
    }
    r = r < 0 ? 0 : r > 31 ? 31 : r;
    g = g < 0 ? 0 : g > 31 ? 31 : g;
    b = b < 0 ? 0 : b > 31 ? 31 : b;
    return (unsigned short)(r | (g << 5) | (b << 10) | (fg & 0x8000));
}

/* Writes one pixel. semi: the primitive is semi-transparent (for textures, only where the texel
   has bit 15). */
static unsigned long sPixels;

static inline void plot(int x, int y, unsigned short c, int semi)
{
    unsigned short *d;
    sPixels++;
    if (x < G.clip_x0 || x > G.clip_x1 || y < G.clip_y0 || y > G.clip_y1)
        return;
    d = &vram[y & (VH - 1)][x & (VW - 1)];
    if (G.check_mask && (*d & 0x8000))
        return;
    if (semi)
        c = blend(*d, c, G.abr);
    *d = c | (G.set_mask ? 0x8000 : 0);
}

/* A texel of the current texture page through the CLUT; 0 means transparent. */
static inline unsigned short texel(int u, int v, int clut_x, int clut_y, int tx, int ty, int tp)
{
    u &= 255;
    v &= 255;
    u = (u & ~(G.tw_mask_x * 8)) | ((G.tw_off_x & G.tw_mask_x) * 8);
    v = (v & ~(G.tw_mask_y * 8)) | ((G.tw_off_y & G.tw_mask_y) * 8);
    switch (tp) {
    case 0: {
        unsigned short w = vram[(ty + v) & (VH - 1)][(tx + (u >> 2)) & (VW - 1)];
        int i = (w >> ((u & 3) * 4)) & 15;
        return vram[clut_y & (VH - 1)][(clut_x + i) & (VW - 1)];
    }
    case 1: {
        unsigned short w = vram[(ty + v) & (VH - 1)][(tx + (u >> 1)) & (VW - 1)];
        int i = (w >> ((u & 1) * 8)) & 255;
        return vram[clut_y & (VH - 1)][(clut_x + i) & (VW - 1)];
    }
    default:
        return vram[(ty + v) & (VH - 1)][(tx + u) & (VW - 1)];
    }
}

/* texel x vertex colour, 128 = 1.0 */
static inline unsigned short modulate(unsigned short t, int r, int g, int b)
{
    int tr = ((t & 31) * r) >> 7, tg = (((t >> 5) & 31) * g) >> 7, tb = (((t >> 10) & 31) * b) >> 7;
    if (tr > 31) tr = 31;
    if (tg > 31) tg = 31;
    if (tb > 31) tb = 31;
    return (unsigned short)(tr | (tg << 5) | (tb << 10) | (t & 0x8000));
}

static inline unsigned short rgb15(int r, int g, int b)
{
    return (unsigned short)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
}

/* ---- triangles ---- */
typedef struct {
    int x, y;
    int r, g, b;
    int u, v;
} Vtx;

typedef struct {
    int gouraud, textured, semi, raw;
    int clut_x, clut_y, tx, ty, tp, abr;
} Mode;

/* For a triangle wound so that cross(b - a, c - a) > 0 (clockwise on a y-down screen), the
   edge from p to q is a top or left edge when it runs up the screen, or along it to the right. */
static int top_left(const Vtx *p, const Vtx *q)
{
    int dx = q->x - p->x, dy = q->y - p->y;
    return dy < 0 || (dy == 0 && dx > 0);
}

static void triangle(const Vtx *a, const Vtx *b, const Vtx *c, const Mode *m)
{
    int minx, maxx, miny, maxy, x, y;
    long long area;
    int saved_abr = G.abr;

    /* the GPU skips polygons too large to draw */
    if (abs(a->x - b->x) > 1023 || abs(b->x - c->x) > 1023 || abs(c->x - a->x) > 1023 ||
        abs(a->y - b->y) > 511 || abs(b->y - c->y) > 511 || abs(c->y - a->y) > 511)
        return;
    area = (long long)(b->x - a->x) * (c->y - a->y) - (long long)(c->x - a->x) * (b->y - a->y);
    if (area == 0)
        return;
    if (area < 0) { /* make it counter-clockwise for the edge tests */
        const Vtx *t = b;
        b = c;
        c = t;
        area = -area;
    }
    minx = a->x; if (b->x < minx) minx = b->x; if (c->x < minx) minx = c->x;
    maxx = a->x; if (b->x > maxx) maxx = b->x; if (c->x > maxx) maxx = c->x;
    miny = a->y; if (b->y < miny) miny = b->y; if (c->y < miny) miny = c->y;
    maxy = a->y; if (b->y > maxy) maxy = b->y; if (c->y > maxy) maxy = c->y;
    if (minx < G.clip_x0) minx = G.clip_x0;
    if (miny < G.clip_y0) miny = G.clip_y0;
    if (maxx > G.clip_x1 + 1) maxx = G.clip_x1 + 1;
    if (maxy > G.clip_y1 + 1) maxy = G.clip_y1 + 1;
    if (m->textured)
        G.abr = m->abr;

    for (y = miny; y < maxy; y++) {
        for (x = minx; x < maxx; x++) {
            /* edge functions; top-left rule: pixels on right/bottom edges are not drawn */
            long long w0 = (long long)(b->x - a->x) * (y - a->y) - (long long)(b->y - a->y) * (x - a->x);
            long long w1 = (long long)(c->x - b->x) * (y - b->y) - (long long)(c->y - b->y) * (x - b->x);
            long long w2 = (long long)(a->x - c->x) * (y - c->y) - (long long)(a->y - c->y) * (x - c->x);
            unsigned short col;
            int cr, cg, cb;
            /* with area > 0 every weight is >= 0 inside; on an edge (weight 0) a pixel is
               drawn only for top and left edges, as the GPU does */
            if (w0 < 0 || w1 < 0 || w2 < 0)
                continue;
            if (w0 == 0 && !top_left(a, b)) continue;
            if (w1 == 0 && !top_left(b, c)) continue;
            if (w2 == 0 && !top_left(c, a)) continue;
            /* barycentric weights: w1 belongs to a, w2 to b, w0 to c */
            if (m->gouraud) {
                cr = (int)((a->r * w1 + b->r * w2 + c->r * w0) / area);
                cg = (int)((a->g * w1 + b->g * w2 + c->g * w0) / area);
                cb = (int)((a->b * w1 + b->b * w2 + c->b * w0) / area);
            } else {
                cr = a->r; cg = a->g; cb = a->b;
            }
            if (m->textured) {
                int u = (int)((a->u * w1 + b->u * w2 + c->u * w0) / area);
                int v = (int)((a->v * w1 + b->v * w2 + c->v * w0) / area);
                unsigned short t = texel(u, v, m->clut_x, m->clut_y, m->tx, m->ty, m->tp);
                if (t == 0)
                    continue;
                col = m->raw ? t : modulate(t, cr, cg, cb);
                plot(x, y, col, m->semi && (t & 0x8000));
            } else {
                plot(x, y, rgb15(cr, cg, cb), m->semi);
            }
        }
    }
    G.abr = saved_abr;
}

/* ---- GP0 commands ---- */
static int cmd_polygon(const u_long *w)
{
    unsigned code = w[0] >> 24;
    int gouraud = (code >> 4) & 1, quad = (code >> 3) & 1, textured = (code >> 2) & 1;
    int n = quad ? 4 : 3, i, k = 0;
    Vtx v[4];
    Mode m;
    unsigned col = w[k++] & 0xffffff;

    memset(&m, 0, sizeof m);
    m.gouraud = gouraud;
    m.textured = textured;
    m.semi = (code >> 1) & 1;
    m.raw = code & 1;
    for (i = 0; i < n; i++) {
        unsigned xy;
        if (i > 0 && gouraud)
            col = w[k++] & 0xffffff;
        v[i].r = col & 0xff;
        v[i].g = (col >> 8) & 0xff;
        v[i].b = (col >> 16) & 0xff;
        xy = w[k++];
        v[i].x = ((int)(xy << 21) >> 21) + G.ofs_x;
        v[i].y = ((int)((xy >> 16) << 21) >> 21) + G.ofs_y;
        if (textured) {
            unsigned uv = w[k++];
            v[i].u = uv & 0xff;
            v[i].v = (uv >> 8) & 0xff;
            if (i == 0) {
                m.clut_x = ((uv >> 16) & 0x3f) * 16;
                m.clut_y = (uv >> 22) & 0x1ff;
            } else if (i == 1) {
                unsigned tpage = uv >> 16;
                m.tx = (tpage & 0xf) * 64;
                m.ty = ((tpage >> 4) & 1) * 256;
                m.abr = (tpage >> 5) & 3;
                m.tp = (tpage >> 7) & 3;
                /* textured polygons also set the draw mode's page (as GP0(E1)) */
                set_tpage(tpage);
            }
        }
    }
    if (!textured)
        m.abr = G.abr;
    if (!m.semi || !textured)
        ; /* untextured semi-transparency uses the current mode */
    triangle(&v[0], &v[1], &v[2], &m);
    if (quad)
        triangle(&v[1], &v[2], &v[3], &m);
    return k;
}

static int poly_len(unsigned code)
{
    int gouraud = (code >> 4) & 1, quad = (code >> 3) & 1, textured = (code >> 2) & 1;
    int n = quad ? 4 : 3;
    return 1 + n + (textured ? n : 0) + (gouraud ? n - 1 : 0);
}

static void line(int x0, int y0, int x1, int y1, int r0, int g0, int b0, int r1, int g1, int b1,
                 int gouraud, int semi)
{
    int dx = abs(x1 - x0), dy = abs(y1 - y0), steps = dx > dy ? dx : dy, i;
    if (dx > 1023 || dy > 511)
        return;
    for (i = 0; i <= steps; i++) {
        int x = steps ? x0 + (x1 - x0) * i / steps : x0;
        int y = steps ? y0 + (y1 - y0) * i / steps : y0;
        int r = r0, g = g0, b = b0;
        if (gouraud && steps) {
            r = r0 + (r1 - r0) * i / steps;
            g = g0 + (g1 - g0) * i / steps;
            b = b0 + (b1 - b0) * i / steps;
        }
        plot(x, y, rgb15(r, g, b), semi);
    }
}

static int cmd_line(const u_long *w, int max)
{
    unsigned code = w[0] >> 24;
    int gouraud = (code >> 4) & 1, poly = (code >> 3) & 1, semi = (code >> 1) & 1;
    int k = 0;
    unsigned col = w[k++] & 0xffffff;
    unsigned xy = w[k++];
    int px = ((int)(xy << 21) >> 21) + G.ofs_x, py = ((int)((xy >> 16) << 21) >> 21) + G.ofs_y;
    int pr = col & 0xff, pg = (col >> 8) & 0xff, pb = (col >> 16) & 0xff;

    for (;;) {
        unsigned ncol = col, nxy;
        int nx, ny;
        if (k >= max)
            break;
        if (poly && (w[k] & 0xf000f000) == 0x50005000) {
            k++;
            break;
        }
        if (gouraud) {
            ncol = w[k++] & 0xffffff;
            if (k >= max)
                break;
        }
        nxy = w[k++];
        nx = ((int)(nxy << 21) >> 21) + G.ofs_x;
        ny = ((int)((nxy >> 16) << 21) >> 21) + G.ofs_y;
        line(px, py, nx, ny, pr, pg, pb, ncol & 0xff, (ncol >> 8) & 0xff, (ncol >> 16) & 0xff, gouraud, semi);
        px = nx;
        py = ny;
        pr = ncol & 0xff;
        pg = (ncol >> 8) & 0xff;
        pb = (ncol >> 16) & 0xff;
        if (!poly)
            break;
    }
    return k;
}

static int cmd_rect(const u_long *w)
{
    unsigned code = w[0] >> 24;
    int size = (code >> 3) & 3, textured = (code >> 2) & 1, semi = (code >> 1) & 1, raw = code & 1;
    int k = 0, x0, y0, wdt, hgt, x, y, u0 = 0, v0 = 0, cx = 0, cy = 0;
    unsigned col = w[k++] & 0xffffff, xy = w[k++];
    int r = col & 0xff, g = (col >> 8) & 0xff, b = (col >> 16) & 0xff;

    x0 = ((int)(xy << 21) >> 21) + G.ofs_x;
    y0 = ((int)((xy >> 16) << 21) >> 21) + G.ofs_y;
    if (textured) {
        unsigned uv = w[k++];
        u0 = uv & 0xff;
        v0 = (uv >> 8) & 0xff;
        cx = ((uv >> 16) & 0x3f) * 16;
        cy = (uv >> 22) & 0x1ff;
    }
    switch (size) {
    case 0: wdt = w[k] & 0x3ff; hgt = (w[k] >> 16) & 0x1ff; k++; break;
    case 1: wdt = hgt = 1; break;
    case 2: wdt = hgt = 8; break;
    default: wdt = hgt = 16; break;
    }
    for (y = 0; y < hgt; y++)
        for (x = 0; x < wdt; x++) {
            if (textured) {
                unsigned short t = texel(u0 + x, v0 + y, cx, cy, G.tx, G.ty, G.tp);
                if (t == 0)
                    continue;
                plot(x0 + x, y0 + y, raw ? t : modulate(t, r, g, b), semi && (t & 0x8000));
            } else {
                plot(x0 + x, y0 + y, rgb15(r, g, b), semi);
            }
        }
    return k;
}

static int rect_len(unsigned code)
{
    return 2 + ((code >> 2) & 1) + (((code >> 3) & 3) == 0 ? 1 : 0);
}

static void fill(int x, int y, int w, int h, unsigned short c)
{
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            vram[(y + j) & (VH - 1)][(x + i) & (VW - 1)] = c;
}

static void copy_rect(int sx, int sy, int dx, int dy, int w, int h)
{
    static unsigned short tmp[VH * VW];
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            tmp[j * w + i] = vram[(sy + j) & (VH - 1)][(sx + i) & (VW - 1)];
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            vram[(dy + j) & (VH - 1)][(dx + i) & (VW - 1)] = tmp[j * w + i];
}

static void env_cmd(unsigned v)
{
    switch (v >> 24) {
    case 0xe1:
        set_tpage(v & 0x3ff);
        break;
    case 0xe2:
        G.tw_mask_x = v & 31;
        G.tw_mask_y = (v >> 5) & 31;
        G.tw_off_x = (v >> 10) & 31;
        G.tw_off_y = (v >> 15) & 31;
        break;
    case 0xe3:
        G.clip_x0 = v & 1023;
        G.clip_y0 = (v >> 10) & 511;
        break;
    case 0xe4:
        G.clip_x1 = v & 1023;
        G.clip_y1 = (v >> 10) & 511;
        break;
    case 0xe5:
        G.ofs_x = (int)(v << 21) >> 21;
        G.ofs_y = (int)((v >> 11) << 21) >> 21;
        break;
    case 0xe6:
        G.set_mask = v & 1;
        G.check_mask = (v >> 1) & 1;
        break;
    }
}

/* Runs one GP0 command at w (at most max words); returns the words it took. */
static int gp0(const u_long *w, int max)
{
    unsigned code = w[0] >> 24;
    switch (code >> 5) {
    case 1:
        if (poly_len(code) > max)
            return max;
        return cmd_polygon(w);
    case 2:
        return cmd_line(w, max);
    case 3:
        if (rect_len(code) > max)
            return max;
        return cmd_rect(w);
    case 4: /* VRAM to VRAM */
        if (max >= 4)
            copy_rect(w[1] & 0x3ff, (w[1] >> 16) & 0x1ff, w[2] & 0x3ff, (w[2] >> 16) & 0x1ff,
                      ((w[3] - 1) & 0x3ff) + 1, (((w[3] >> 16) - 1) & 0x1ff) + 1);
        return 4;
    case 5: { /* CPU to VRAM, carried in the packet */
        int x = w[1] & 0x3ff, y = (w[1] >> 16) & 0x1ff, ww = w[2] & 0xffff, hh = w[2] >> 16;
        const unsigned short *src = (const unsigned short *)(w + 3);
        int i, j;
        for (j = 0; j < hh; j++)
            for (i = 0; i < ww; i++)
                vram[(y + j) & (VH - 1)][(x + i) & (VW - 1)] = *src++;
        return 3 + (ww * hh + 1) / 2;
    }
    case 7:
        env_cmd(w[0]);
        return 1;
    default:
        if (code == 0x02 && max >= 3) {
            unsigned c = w[0];
            fill(w[1] & 0x3f0, (w[1] >> 16) & 0x1ff, ((w[2] & 0x3ff) + 15) & ~15, (w[2] >> 16) & 0x1ff,
                 rgb15(c & 0xff, (c >> 8) & 0xff, (c >> 16) & 0xff));
            return 3;
        }
        return 1; /* NOP, cache clear, unknown */
    }
}

/* ---- ordering tables ---- */
#define TERMINATOR 0xffffff

void PortCost(double us);

void DrawOTag(u_long *p)
{
    u_long *node = p;
    int guard = 0;
    while (node && guard++ < 1000000) {
        u_long tag = *node;
        int len = tag >> 24, k = 0;
        while (k < len)
            k += gp0(node + 1 + k, len - k);
        if ((tag & 0xffffff) == TERMINATOR)
            break;
        node = (u_long *)(tag & 0xffffff);
    }
    PortCost(sPixels * 0.05);
    sPixels = 0;
}

void DrawPrim(void *p)
{
    u_long *w = (u_long *)p;
    int len = w[0] >> 24, k = 0;
    while (k < len)
        k += gp0(w + 1 + k, len - k);
}

u_long *ClearOTagR(u_long *ot, int n)
{
    int i;
    for (i = n - 1; i > 0; i--)
        ot[i] = (u_long)&ot[i - 1] & 0xffffff;
    ot[0] = TERMINATOR;
    return ot;
}

u_long *ClearOTag(u_long *ot, int n)
{
    int i;
    for (i = 0; i < n - 1; i++)
        ot[i] = (u_long)&ot[i + 1] & 0xffffff;
    ot[n - 1] = TERMINATOR;
    return ot;
}

void AddPrim(void *ot, void *p)
{
    u_long *o = (u_long *)ot, *q = (u_long *)p;
    *q = (*q & 0xff000000) | (*o & 0xffffff);
    *o = (*o & 0xff000000) | ((u_long)q & 0xffffff);
}

void TermPrim(void *p)
{
    *(u_long *)p |= TERMINATOR;
}

void SetSemiTrans(void *p, int abe)
{
    u_char *code = (u_char *)p + 7;
    if (abe)
        *code |= 2;
    else
        *code &= ~2;
}

/* ---- images ---- */
int LoadImage(RECT *r, u_long *p)
{
    const unsigned short *src = (const unsigned short *)p;
    int i, j;
    for (j = 0; j < r->h; j++)
        for (i = 0; i < r->w; i++)
            vram[(r->y + j) & (VH - 1)][(r->x + i) & (VW - 1)] = *src++;
    return 0;
}

int LoadImage2(RECT *r, u_long *p) { return LoadImage(r, p); }

int StoreImage(RECT *r, u_long *p)
{
    unsigned short *dst = (unsigned short *)p;
    int i, j;
    if (!p)
        return -1;
    for (j = 0; j < r->h; j++)
        for (i = 0; i < r->w; i++)
            *dst++ = vram[(r->y + j) & (VH - 1)][(r->x + i) & (VW - 1)];
    return 0;
}

int StoreImage2(RECT *r, u_long *p) { return StoreImage(r, p); }

int MoveImage(RECT *r, int x, int y)
{
    copy_rect(r->x, r->y, x, y, r->w, r->h);
    return 0;
}

int ClearImage(RECT *r, u_char rr, u_char gg, u_char bb)
{
    fill(r->x, r->y, r->w, r->h, rgb15(rr, gg, bb));
    return 0;
}

int ClearImage2(RECT *r, u_char rr, u_char gg, u_char bb) { return ClearImage(r, rr, gg, bb); }

u_short GetTPage(int tp, int abr, int x, int y)
{
    return (u_short)(((tp & 3) << 7) | ((abr & 3) << 5) | ((y & 256) >> 4) | ((x & 1023) >> 6));
}

u_short GetClut(int x, int y)
{
    return (u_short)((y << 6) | ((x >> 4) & 63));
}

u_short LoadClut(u_long *clut, int x, int y)
{
    RECT r = {x, y, 256, 1};
    LoadImage(&r, clut);
    return GetClut(x, y);
}

u_short LoadClut2(u_long *clut, int x, int y)
{
    RECT r = {x, y, 16, 1};
    LoadImage(&r, clut);
    return GetClut(x, y);
}

u_short LoadTPage(u_long *pix, int tp, int abr, int x, int y, int w, int h)
{
    RECT r = {x, y, w, h};
    if (tp == 0)
        r.w = w / 4;
    else if (tp == 1)
        r.w = w / 2;
    LoadImage(&r, pix);
    return GetTPage(tp, abr, x, y);
}

/* ---- environments ---- */
DRAWENV *PutDrawEnv(DRAWENV *env)
{
    activeDrawEnv = *env;
    G.clip_x0 = env->clip.x;
    G.clip_y0 = env->clip.y;
    G.clip_x1 = env->clip.x + env->clip.w - 1;
    G.clip_y1 = env->clip.y + env->clip.h - 1;
    G.ofs_x = env->ofs[0];
    G.ofs_y = env->ofs[1];
    set_tpage(env->tpage | (env->dtd ? 0x200 : 0));
    G.tw_mask_x = (env->tw.w ? ((~(env->tw.w - 1)) >> 3) & 31 : 0);
    G.tw_mask_y = (env->tw.h ? ((~(env->tw.h - 1)) >> 3) & 31 : 0);
    G.tw_off_x = (env->tw.x >> 3) & 31;
    G.tw_off_y = (env->tw.y >> 3) & 31;
    if (env->isbg)
        fill(env->clip.x, env->clip.y, env->clip.w, env->clip.h, rgb15(env->r0, env->g0, env->b0));
    return env;
}

DISPENV *PutDispEnv(DISPENV *env)
{
    activeDispEnv = *env;
    return env;
}

DRAWENV *SetDefDrawEnv(DRAWENV *env, int x, int y, int w, int h)
{
    memset(env, 0, sizeof *env);
    env->clip.x = x;
    env->clip.y = y;
    env->clip.w = w;
    env->clip.h = h;
    env->ofs[0] = x;
    env->ofs[1] = y;
    env->tpage = 10;
    env->dtd = 1;
    return env;
}

DISPENV *SetDefDispEnv(DISPENV *env, int x, int y, int w, int h)
{
    memset(env, 0, sizeof *env);
    env->disp.x = x;
    env->disp.y = y;
    env->disp.w = w;
    env->disp.h = h;
    return env;
}

int ResetGraph(int mode)
{
    if (mode == 0) {
        memset(&G, 0, sizeof G);
        G.clip_x1 = VW - 1;
        G.clip_y1 = VH - 1;
    }
    return 0;
}

void SetDispMask(int mask)
{
    G.disp_on = mask;
}

int DrawSync(int mode)
{
    return 0;
}

u_int DrawSyncCallback(void (*func)(void))
{
    return 0;
}

/* the debug font: nothing in the game draws it (docs/findings.md) */
void FntLoad(int tx, int ty) {}
int FntOpen(int x, int y, int w, int h, int isbg, int n) { return 0; }
int FntPrint(char *fmt, ...) { return 0; }
u_long *FntFlush(int id) { return 0; }
void SetDumpFnt(int id) {}

/* ---- the window ---- */
extern SDL_Window *g_window;
int g_windowWidth, g_windowHeight;
static SDL_Renderer *sRenderer;
static SDL_Texture *sTexture;
static unsigned int sFrame[640 * 512];
static Uint32 sLastPresent;

int PortGpuInitWindow(const char *title, int w, int h, int fullscreen)
{
    g_window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h,
                                SDL_WINDOW_RESIZABLE | (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    if (!g_window)
        return 0;
    g_windowWidth = w;
    g_windowHeight = h;
    sRenderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_ACCELERATED);
    if (!sRenderer)
        sRenderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_SOFTWARE);
    if (!sRenderer)
        return 0;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    sTexture = SDL_CreateTexture(sRenderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 640, 512);
    ResetGraph(0);
    return sTexture != 0;
}

/* Scans out the display area of VRAM to the window. */
void PortGpuPresent(void)
{
    int w = activeDispEnv.disp.w, h = activeDispEnv.disp.h, x, y;
    int sx = activeDispEnv.disp.x, sy = activeDispEnv.disp.y;
    SDL_Rect src, dst;
    int ww, wh;

    if (!sRenderer)
        return;
    if (w <= 0 || h <= 0 || w > 640)
        w = 320;
    if (h <= 0 || h > 512)
        h = 240;
    for (y = 0; y < h; y++) {
        unsigned int *out = &sFrame[y * 640];
        if (!G.disp_on) {
            memset(out, 0, w * 4);
            continue;
        }
        if (activeDispEnv.isrgb24) {
            const unsigned char *row = (const unsigned char *)&vram[(sy + y) & (VH - 1)][0];
            for (x = 0; x < w; x++) {
                int byte = sx * 2 + x * 3;
                unsigned r = row[byte % (VW * 2)], g = row[(byte + 1) % (VW * 2)], b = row[(byte + 2) % (VW * 2)];
                out[x] = 0xff000000 | (r << 16) | (g << 8) | b;
            }
        } else {
            const unsigned short *row = vram[(sy + y) & (VH - 1)];
            for (x = 0; x < w; x++) {
                unsigned short p = row[(sx + x) & (VW - 1)];
                unsigned r = (p & 31) << 3, g = ((p >> 5) & 31) << 3, b = ((p >> 10) & 31) << 3;
                out[x] = 0xff000000 | ((r | r >> 5) << 16) | ((g | g >> 5) << 8) | (b | b >> 5);
            }
        }
    }
    SDL_UpdateTexture(sTexture, 0, sFrame, 640 * 4);
    src.x = 0;
    src.y = 0;
    src.w = w;
    src.h = h;
    /* 4:3, letterboxed in the window */
    SDL_GetWindowSize(g_window, &ww, &wh);
    if (ww * 3 > wh * 4) {
        dst.h = wh;
        dst.w = wh * 4 / 3;
    } else {
        dst.w = ww;
        dst.h = ww * 3 / 4;
    }
    dst.x = (ww - dst.w) / 2;
    dst.y = (wh - dst.h) / 2;
    SDL_SetRenderDrawColor(sRenderer, 0, 0, 0, 255);
    SDL_RenderClear(sRenderer);
    SDL_RenderCopy(sRenderer, sTexture, &src, &dst);
    SDL_RenderPresent(sRenderer);
    sLastPresent = SDL_GetTicks();
}

/* debugging: dump VRAM (F-keys in PsyCross call this) */
void PortGpuDumpVram(const char *path)
{
    FILE *f = fopen(path, "wb");
    int x, y;
    if (!f)
        return;
    fprintf(f, "P6\n%d %d\n255\n", VW, VH);
    for (y = 0; y < VH; y++)
        for (x = 0; x < VW; x++) {
            unsigned short p = vram[y][x];
            unsigned char rgb[3] = {(p & 31) << 3, ((p >> 5) & 31) << 3, ((p >> 10) & 31) << 3};
            fwrite(rgb, 1, 3, f);
        }
    fclose(f);
}
