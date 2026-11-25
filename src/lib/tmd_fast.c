/* The TMD polygon routines GsSortObject4 calls through its _GsFCALL table (Sony's libgte
 * f3/g3/ft3/gt3/f4/g4/ft4/gt4.s and libgs's daf/dag*gf*.s), rewritten in C for the PC port.
 *
 * Each routine walks a run of one TMD primitive kind, transforms its vertices with the GTE
 * (PsyCross emulates it register by register), culls back faces and off-screen polygons,
 * lights it and links a GPU packet into the ordering table, exactly as the MIPS code does:
 *
 *   L     lit:      NCCS (or NCCT) of the normal(s) against the polygon colour
 *   LFG   lit+fog:  NCDS (or NCDT)
 *   NL    no light: the polygon colour as it is
 *   N...  primitives with no normals (the TMD's light-off flag): colours as stored
 *   ...G* the GsTMDFlagGRD variants (one colour per vertex)
 *
 * The layouts below are byte offsets into a primitive, read off the original assembly. */
#include <sys/types.h>
#include <libgte.h>
#include <libgpu.h>
#include <libgs.h>
#include <inline_c.h>

extern u_long GsTON;
void PortCost(double us);

enum {
    R_VXY0 = 0, R_VZ0 = 1, R_RGB = 6, R_OTZ = 7,
    R_SXY0 = 12, R_SXY1 = 13, R_SXY2 = 14, R_RGB2 = 22, R_MAC0 = 24, R_FLAG = 31
};
#define OP_RTPS  0x0180001
#define OP_RTPT  0x0280030
#define OP_NCLIP 0x1400006
#define OP_AVSZ3 0x158002D
#define OP_AVSZ4 0x168002E
#define OP_NCCS  0x108041B
#define OP_NCDS  0x0E80413

enum { M_L, M_LFG, M_NL, M_N };

typedef struct {
    unsigned char nv;       /* 3 or 4 vertices */
    unsigned char stride;   /* bytes per primitive */
    unsigned char gouraud;  /* the packet carries a colour per vertex */
    unsigned char textured;
    unsigned char grd;      /* a GsTMDFlagGRD routine (libgs daf/dag) */
    signed char v[4];       /* vertex indices (u16) */
    signed char n[4];       /* normal indices (u16), n[0] alone for a flat normal; -1 none */
    signed char c[4];       /* colour words; c[0] alone for one colour; -1 none (textured, lit) */
    signed char uv[4];      /* uv/clut/tpage words */
} Layout;

static const u_long *at_index(const void *base, const u_char *prim, int off)
{
    return (const u_long *)((const char *)base + (*(const u_short *)(prim + off) << 3));
}

static void load_v(int reg, const u_long *sv)
{
    MTC2(sv[0], reg);
    MTC2(sv[1], reg + 1);
}

/* Lights one vertex: the base colour in RGB, the normal in V0; the result is RGB2. */
static u_long light(int mode, u_long base, const u_long *normal)
{
    MTC2(base, R_RGB);
    load_v(R_VXY0, normal);
    doCOP2(mode == M_LFG ? OP_NCDS : OP_NCCS);
    return MFC2(R_RGB2);
}

/* debugging: why polygons were dropped (LAIN_DEBUG_TMD) */
unsigned long gTmdStats[5]; /* drawn, flag after RTPT, back face, flag after RTPS, last flag */

static PACKET *run(const Layout *L, int mode, const u_char *prim, const void *vert, const void *norm,
                   PACKET *packet, int n, int shift, GsOT *ot)
{
    const int words_per_vertex = 1 + L->textured + (L->gouraud ? 1 : 0);
    const int len = words_per_vertex * L->nv + (L->gouraud ? 0 : 1);
    u_long *org = (u_long *)ot->org;

    PortCost(n * 5.0);

    for (; n > 0; n--, prim += L->stride) {
        u_long xy[4], col[4], otz, code;
        u_long *p = (u_long *)packet, *tag, t;
        int i;

        load_v(0, at_index(vert, prim, L->v[0]));
        load_v(2, at_index(vert, prim, L->v[1]));
        load_v(4, at_index(vert, prim, L->v[2]));
        doCOP2(OP_RTPT);
        if ((int)CFC2(R_FLAG) < 0) {
            gTmdStats[1]++;
            gTmdStats[4] = CFC2(R_FLAG);
            continue;
        }
        doCOP2(OP_NCLIP);
        if ((int)MFC2(R_MAC0) <= 0) {
            gTmdStats[2]++;
            continue;
        }
        xy[0] = MFC2(R_SXY0);
        xy[1] = MFC2(R_SXY1);
        xy[2] = MFC2(R_SXY2);
        if (L->nv == 4) {
            load_v(R_VXY0, at_index(vert, prim, L->v[3]));
            doCOP2(OP_RTPS);
            if ((int)CFC2(R_FLAG) < 0) {
                gTmdStats[3]++;
                gTmdStats[4] = CFC2(R_FLAG);
                continue;
            }
            xy[3] = MFC2(R_SXY2);
            doCOP2(OP_AVSZ4);
        } else {
            doCOP2(OP_AVSZ3);
        }
        otz = MFC2(R_OTZ);

        /* The colour words. */
        if (L->grd) {
            u_long base0 = (*(const u_long *)(prim + L->c[0]) & 0xffffff) | ((u_long)(prim[3] | 0x10) << 24);
            for (i = 0; i < L->nv; i++) {
                u_long base = i ? *(const u_long *)(prim + L->c[i]) : base0;
                if (mode == M_NL)
                    col[i] = base;
                else
                    col[i] = light(mode, base, at_index(norm, prim, L->n[L->n[1] >= 0 ? i : 0]));
            }
            col[0] = (col[0] & 0xffffff) | (base0 & 0xff000000);
        } else {
            u_long base;
            if (L->textured) {
                code = (u_long)((prim[3] | (GsTON << 1)) & (mode == M_N ? ~1u : 0xffu)) & 0xff;
                if (L->c[0] >= 0)
                    base = (*(const u_long *)(prim + L->c[0]) & 0xffffff) | (code << 24);
                else
                    base = 0x808080 | (code << 24);
            } else {
                base = *(const u_long *)(prim + L->c[0]) | (GsTON << 25);
            }
            if (mode == M_N) {
                col[0] = base;
                for (i = 1; i < L->nv; i++)
                    col[i] = (L->gouraud && L->c[i] >= 0) ? *(const u_long *)(prim + L->c[i]) : base;
            } else if (mode == M_NL) {
                for (i = 0; i < L->nv; i++)
                    col[i] = base;
            } else if (L->n[1] >= 0) {
                for (i = 0; i < L->nv; i++)
                    col[i] = light(mode, base, at_index(norm, prim, L->n[i]));
            } else {
                col[0] = light(mode, base, at_index(norm, prim, L->n[0]));
                for (i = 1; i < L->nv; i++)
                    col[i] = col[0];
            }
        }

        /* The packet: colour, xy, uv per vertex, as the GPU reads them. */
        {
            int w = 1;
            for (i = 0; i < L->nv; i++) {
                if (i == 0 || L->gouraud)
                    p[w++] = col[i];
                p[w++] = xy[i];
                if (L->textured)
                    p[w++] = *(const u_long *)(prim + L->uv[i]);
            }
        }

        /* Prepend it to the ordering table. */
        if (L->grd) {
            tag = org + ((otz >> shift) << 0);
            t = *tag;
            p[0] = ((u_long)len << 24) | (t & 0xffffff);
            *tag = (u_long)p & 0xffffff;
        } else {
            tag = org + (((otz - ot->offset) >> shift) & 0xffff);
            t = *tag;
            p[0] = ((u_long)len << 24) | (t & 0xffffff);
            *tag = (t & 0xff000000) | ((u_long)p & 0xffffff);
        }
        packet += (len + 1) * 4;
        gTmdStats[0]++;
    }
    return packet;
}

/* Layouts: nv, stride, gouraud, textured, grd, v[], n[], c[], uv[] */
static const Layout F3   = { 3, 16, 0, 0, 0, {10, 12, 14, -1}, { 8, -1, -1, -1}, { 4, -1, -1, -1}, {-1, -1, -1, -1} };
static const Layout G3   = { 3, 20, 1, 0, 0, {10, 14, 18, -1}, { 8, 12, 16, -1}, { 4, -1, -1, -1}, {-1, -1, -1, -1} };
static const Layout TF3  = { 3, 24, 0, 1, 0, {18, 20, 22, -1}, {16, -1, -1, -1}, {-1, -1, -1, -1}, { 4,  8, 12, -1} };
static const Layout TG3  = { 3, 28, 1, 1, 0, {18, 22, 26, -1}, {16, 20, 24, -1}, {-1, -1, -1, -1}, { 4,  8, 12, -1} };
static const Layout F4   = { 4, 20, 0, 0, 0, {10, 12, 14, 16}, { 8, -1, -1, -1}, { 4, -1, -1, -1}, {-1, -1, -1, -1} };
static const Layout G4   = { 4, 24, 1, 0, 0, {10, 14, 18, 22}, { 8, 12, 16, 20}, { 4, -1, -1, -1}, {-1, -1, -1, -1} };
static const Layout TF4  = { 4, 32, 0, 1, 0, {22, 24, 26, 28}, {20, -1, -1, -1}, {-1, -1, -1, -1}, { 4,  8, 12, 16} };
static const Layout TG4  = { 4, 36, 1, 1, 0, {22, 26, 30, 34}, {20, 24, 28, 32}, {-1, -1, -1, -1}, { 4,  8, 12, 16} };
static const Layout NF3  = { 3, 16, 0, 0, 0, { 8, 10, 12, -1}, {-1, -1, -1, -1}, { 4, -1, -1, -1}, {-1, -1, -1, -1} };
static const Layout NG3  = { 3, 24, 1, 0, 0, {16, 18, 20, -1}, {-1, -1, -1, -1}, { 4,  8, 12, -1}, {-1, -1, -1, -1} };
static const Layout NTF3 = { 3, 28, 0, 1, 0, {20, 22, 24, -1}, {-1, -1, -1, -1}, {16, -1, -1, -1}, { 4,  8, 12, -1} };
static const Layout NTG3 = { 3, 36, 1, 1, 0, {28, 30, 32, -1}, {-1, -1, -1, -1}, {16, 20, 24, -1}, { 4,  8, 12, -1} };
static const Layout NF4  = { 4, 16, 0, 0, 0, { 8, 10, 12, 14}, {-1, -1, -1, -1}, { 4, -1, -1, -1}, {-1, -1, -1, -1} };
static const Layout NG4  = { 4, 28, 1, 0, 0, {20, 22, 24, 26}, {-1, -1, -1, -1}, { 4,  8, 12, 16}, {-1, -1, -1, -1} };
static const Layout NTF4 = { 4, 32, 0, 1, 0, {24, 26, 28, 30}, {-1, -1, -1, -1}, {20, -1, -1, -1}, { 4,  8, 12, 16} };
static const Layout NTG4 = { 4, 44, 1, 1, 0, {36, 38, 40, 42}, {-1, -1, -1, -1}, {20, 24, 28, 32}, { 4,  8, 12, 16} };
static const Layout F3G  = { 3, 24, 1, 0, 1, {18, 20, 22, -1}, {16, -1, -1, -1}, { 4,  8, 12, -1}, {-1, -1, -1, -1} };
static const Layout G3G  = { 3, 28, 1, 0, 1, {18, 22, 26, -1}, {16, 20, 24, -1}, { 4,  8, 12, -1}, {-1, -1, -1, -1} };
static const Layout F4G  = { 4, 32, 1, 0, 1, {22, 24, 26, 28}, {20, -1, -1, -1}, { 4,  8, 12, 16}, {-1, -1, -1, -1} };
static const Layout G4G  = { 4, 36, 1, 0, 1, {22, 26, 30, 34}, {20, 24, 28, 32}, { 4,  8, 12, 16}, {-1, -1, -1, -1} };

/* Primitives with normals: (prim, vertices, normals, packet, count, shift, ot, scratch). */
#define LIT(name, lay, mode)                                                                 \
    PACKET *name(u_long *prim, u_long *vert, u_long *norm, PACKET *packet, int n, int shift, \
                 GsOT *ot, u_long *scratch)                                                  \
    {                                                                                        \
        return run(&lay, mode, (const u_char *)prim, vert, norm, packet, n, shift, ot);      \
    }
#define LIT3(kind) \
    LIT(GsTMDfast##kind##L, kind, M_L) LIT(GsTMDfast##kind##LFG, kind, M_LFG) LIT(GsTMDfast##kind##NL, kind, M_NL)

/* Primitives without normals: (prim, vertices, packet, count, shift, ot, scratch). */
#define NOLIGHT(name, lay)                                                                         \
    PACKET *name(u_long *prim, u_long *vert, PACKET *packet, int n, int shift, GsOT *ot, u_long *s) \
    {                                                                                              \
        return run(&lay, M_N, (const u_char *)prim, vert, 0, packet, n, shift, ot);                \
    }

LIT3(F3) LIT3(G3) LIT3(TF3) LIT3(TG3) LIT3(F4) LIT3(G4) LIT3(TF4) LIT3(TG4)

NOLIGHT(GsTMDfastNF3, NF3) NOLIGHT(GsTMDfastNG3, NG3) NOLIGHT(GsTMDfastTNF3, NTF3) NOLIGHT(GsTMDfastTNG3, NTG3)
NOLIGHT(GsTMDfastNF4, NF4) NOLIGHT(GsTMDfastNG4, NG4) NOLIGHT(GsTMDfastTNF4, NTF4) NOLIGHT(GsTMDfastTNG4, NTG4)

LIT(GsTMDfastF3GL, F3G, M_L) LIT(GsTMDfastF3GLFG, F3G, M_LFG) LIT(GsTMDfastF3GNL, F3G, M_NL)
LIT(GsTMDfastG3GL, G3G, M_L) LIT(GsTMDfastG3GLFG, G3G, M_LFG) LIT(GsTMDfastG3GNL, G3G, M_NL)
LIT(GsTMDfastF4GL, F4G, M_L) LIT(GsTMDfastF4GLFG, F4G, M_LFG) LIT(GsTMDfastF4GNL, F4G, M_NL)
LIT(GsTMDfastG4GL, G4G, M_L) LIT(GsTMDfastG4GLFG, G4G, M_LFG) LIT(GsTMDfastG4GNL, G4G, M_NL)

/* The subdividing variants (GsDIV1..5 in an object's attribute). No object of the game sets those
   bits, so GsSortObject4 never reaches them; they draw undivided, as the fast routines do. */
#define DIV_LIT(kind, suf)                                                                     \
    PACKET *GsTMDdiv##kind##suf(u_long *prim, u_long *vert, u_long *norm, PACKET *packet,      \
                                int n, int shift, GsOT *ot, u_long *scratch)                   \
    {                                                                                          \
        return GsTMDfast##kind##suf(prim, vert, norm, packet, n, shift, ot, scratch);          \
    }
#define DIV_LIT3(kind) DIV_LIT(kind, L) DIV_LIT(kind, LFG) DIV_LIT(kind, NL)
#define DIV_N(name)                                                                            \
    PACKET *GsTMDdiv##name(u_long *prim, u_long *vert, PACKET *packet, int n, int shift,      \
                           GsOT *ot, u_long *scratch)                                          \
    {                                                                                          \
        return GsTMDfast##name(prim, vert, packet, n, shift, ot, scratch);                     \
    }
DIV_LIT3(F3) DIV_LIT3(G3) DIV_LIT3(TF3) DIV_LIT3(TG3) DIV_LIT3(F4) DIV_LIT3(G4) DIV_LIT3(TF4) DIV_LIT3(TG4)
DIV_N(NF3) DIV_N(NG3) DIV_N(TNF3) DIV_N(TNG3) DIV_N(NF4) DIV_N(NG4) DIV_N(TNF4) DIV_N(TNG4)
