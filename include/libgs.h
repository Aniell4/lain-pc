/* libgs.h for the PC port: Sony's extended graphics library, re-declared from its documented API.
   Layouts follow Runtime Library 4.x where the game or the decompiled libgs reads fields. */
#ifndef _LIBGS_H_
#define _LIBGS_H_

#include <sys/types.h>
#include <libgte.h>
#include <libgpu.h>

typedef unsigned char PACKET;
#define WORLD ((GsCOORDINATE2 *)0)
#define SCREEN ((GsCOORDINATE2 *)1)

#define GsDOFF   (1u << 31)   /* display off */
#define GsALON   (1u << 30)   /* semi-transparency on */
#define GsAONE   (0u << 28)
#define GsATWO   (1u << 28)
#define GsATHREE (2u << 28)
#define GsAFOUR  (3u << 28)
#define GsLLMOD  (0u << 3)
#define GsLFOG   (1u << 3)
#define GsLNRM   (2u << 3)
#define GsLOFF   (1u << 6)
#define GsDIV1   (1u << 9)
#define GsDIV2   (2u << 9)
#define GsDIV3   (3u << 9)
#define GsDIV4   (4u << 9)
#define GsDIV5   (5u << 9)

#define GsOFSGTE 0
#define GsOFSGPU 4
#define GsINTER  1
#define GsNONINTER 0
#define GsRESET0 0
#define GsRESET3 (3 << 4)


/* TMD primitive mode bytes: 0x20 | gouraud 0x10 | quad 0x08 | textured 0x04 | (semi-trans 0x02) | no light 0x01 */
#define GPU_COM_F3   0x20
#define GPU_COM_TF3  0x24
#define GPU_COM_G3   0x30
#define GPU_COM_TG3  0x34
#define GPU_COM_F4   0x28
#define GPU_COM_TF4  0x2c
#define GPU_COM_G4   0x38
#define GPU_COM_TG4  0x3c
#define GPU_COM_NF3  0x21
#define GPU_COM_NTF3 0x25
#define GPU_COM_NG3  0x31
#define GPU_COM_NTG3 0x35
#define GPU_COM_NF4  0x29
#define GPU_COM_NTF4 0x2d
#define GPU_COM_NG4  0x39
#define GPU_COM_NTG4 0x3d
#define GsTMDFlagGRD 0x04
#define GsDivMODE_NDIV 0
#define GsDivMODE_DIV  1
#define GsLMODE_NORMAL 0
#define GsLMODE_FOG    1
#define GsLMODE_LOFF   2




typedef struct {
    unsigned p : 24;
    unsigned char num : 8;
} GsOT_TAG;

typedef struct {
    unsigned long length;
    GsOT_TAG *org;
    unsigned long offset;
    unsigned long point;
    GsOT_TAG *tag;
} GsOT;

typedef struct GsCOORDINATE2 {
    unsigned long flg;
    MATRIX coord;
    MATRIX workm;
    struct GsCOORDINATE2 *super;
    struct GsCOORDINATE2 *sub;
} GsCOORDINATE2;

typedef struct {
    unsigned long attribute;
    GsCOORDINATE2 *coord2;
    unsigned long *tmd;
    unsigned long id;
} GsDOBJ2;

typedef struct {
    long vpx, vpy, vpz;
    long vrx, vry, vrz;
    long rz;
    GsCOORDINATE2 *super;
} GsRVIEW2;

typedef struct {
    MATRIX view;
    GsCOORDINATE2 *super;
} GsVIEW2;

typedef struct {
    long vx, vy, vz;
    unsigned char r, g, b;
} GsF_LIGHT;

typedef struct {
    unsigned short dqa;
    long dqb;
    unsigned char rfc, gfc, bfc;
} GsFOGPARAM;

typedef struct {
    unsigned long attribute;
    short x, y;
    unsigned short w, h;
    unsigned short tpage;
    unsigned char u, v;
    short cx, cy;
    unsigned char r, g, b;
    short mx, my;
    short scalex, scaley;
    long rotate;
} GsSPRITE;

typedef struct {
    unsigned long attribute;
    short x0, y0;
    short x1, y1;
    unsigned char r, g, b;
} GsLINE;

typedef struct {
    unsigned long attribute;
    short x0, y0;
    short x1, y1;
    unsigned char r0, g0, b0;
    unsigned char r1, g1, b1;
} GsGLINE;

typedef struct {
    unsigned long attribute;
    short x, y;
    unsigned short w, h;
    unsigned char r, g, b;
} GsBOXF;

typedef struct {
    unsigned long pmode;
    short px, py;
    unsigned short pw, ph;
    unsigned long *pixel;
    short cx, cy;
    unsigned short cw, ch;
    unsigned long *clut;
} GsIMAGE;

typedef struct {
    short offx, offy;
} _GsPOSITION;

/* GsSortObject4's dispatch table of TMD primitive routines. */
typedef PACKET *(*_GsTMDFUNC)();
typedef struct {
    _GsTMDFUNC f3[2][3];
    _GsTMDFUNC nf3[2];
    _GsTMDFUNC g3[2][3];
    _GsTMDFUNC ng3[2];
    _GsTMDFUNC tf3[2][3];
    _GsTMDFUNC ntf3[2];
    _GsTMDFUNC tg3[2][3];
    _GsTMDFUNC ntg3[2];
    _GsTMDFUNC f4[2][3];
    _GsTMDFUNC nf4[2];
    _GsTMDFUNC g4[2][3];
    _GsTMDFUNC ng4[2];
    _GsTMDFUNC tf4[2][3];
    _GsTMDFUNC ntf4[2];
    _GsTMDFUNC tg4[2][3];
    _GsTMDFUNC ntg4[2];
    _GsTMDFUNC f3g[3];
    _GsTMDFUNC g3g[3];
    _GsTMDFUNC f4g[3];
    _GsTMDFUNC g4g[3];
} _GsFCALL;

struct TMD_STRUCT {
    unsigned long *vertop;
    unsigned long vern;
    unsigned long *nortop;
    unsigned long norn;
    unsigned long *primtop;
    unsigned long primn;
    unsigned long scale;
};

typedef struct {
    VECTOR scale;
    SVECTOR rotate;
    VECTOR trans;
} GsCOORD2PARAM;

/* Globals the library keeps. */
extern _GsPOSITION POSITION;
extern volatile long HWD0, VWD0;
extern RECT CLIP2;
extern PACKET *GsOUT_PACKET_P;
extern MATRIX GsWSMATRIX, GsWSMATRIX_ORG, GsLIGHTWSMATRIX;
extern MATRIX GsIDMATRIX, GsIDMATRIX2;
extern DRAWENV GsDRAWENV;
extern DISPENV GsDISPENV;
extern short GsORGOFSX, GsORGOFSY;
extern int GsLIGHT_MODE;
extern u_long GsLMODE, GsLIGNR, GsLIOFF, GsNDIV, GsTRATE, GsTON, GsDISPON;
extern u_long GsMATE_C, GsZOVER, GsBACKC;
extern u_long GsADIVZ;
extern short GsADIVW, GsADIVH;
extern long GsCLIP3near, GsCLIP3far;

/* TMD primitive routines (libgte), called through _GsFCALL. */
PACKET *GsTMDfastF3GL(), *GsTMDfastF3GLFG(), *GsTMDfastF3GNL();
PACKET *GsTMDfastG3GL(), *GsTMDfastG3GLFG(), *GsTMDfastG3GNL();
PACKET *GsTMDfastF4GL(), *GsTMDfastF4GLFG(), *GsTMDfastF4GNL();
PACKET *GsTMDfastG4GL(), *GsTMDfastG4GLFG(), *GsTMDfastG4GNL();

/* Routines. */
void GsInitGraph(unsigned short x, unsigned short y, unsigned short intmode, unsigned short dith, unsigned short varmmode);
void GsInitGraph2(unsigned short x, unsigned short y, unsigned short intmode, unsigned short dith, unsigned short varmmode);
void GsInit3D(void);
void GsDefDispBuff(unsigned short x0, unsigned short y0, unsigned short x1, unsigned short y1);
void GsDefDispBuff2(unsigned short x0, unsigned short y0, unsigned short x1, unsigned short y1);
void GsSwapDispBuff(void);
int GsGetActiveBuff(void);
void GsSetDrawBuffClip(void);
void GsSetDrawBuffOffset(void);
void GsSetWorkBase(PACKET *base);
PACKET *GsGetWorkBase(void);
void GsClearOt(unsigned short offset, unsigned short point, GsOT *otp);
GsOT *GsSortOt(GsOT *ot_src, GsOT *ot_dest);
void GsDrawOt(GsOT *ot);
void GsSortClear(unsigned char r, unsigned char g, unsigned char b, GsOT *ot);
void GsSortSprite(GsSPRITE *sp, GsOT *ot, unsigned short pri);
void GsSortFastSprite(GsSPRITE *sp, GsOT *ot, unsigned short pri);
void GsSortLine(GsLINE *lp, GsOT *ot, unsigned short pri);
void GsSortGLine(GsGLINE *lp, GsOT *ot, unsigned short pri);
void GsSortBoxFill(GsBOXF *bp, GsOT *ot, unsigned short pri);
void GsSortPoly(void *pp, GsOT *ot, unsigned short pri);
void GsSortObject4(GsDOBJ2 *objp, GsOT *ot, int shift, u_long *scratch);
void GsLinkObject4(unsigned long tmd_base, GsDOBJ2 *objp, int n);
void GsMapModelingData(unsigned long *p);
void GsGetTimInfo(unsigned long *im, GsIMAGE *tim);
void GsInitCoordinate2(GsCOORDINATE2 *super, GsCOORDINATE2 *base);
void GsGetLw(GsCOORDINATE2 *coord, MATRIX *m);
void GsGetLs(GsCOORDINATE2 *coord, MATRIX *m);
void GsGetLws(GsCOORDINATE2 *coord, MATRIX *lw, MATRIX *ls);
void GsSetLightMatrix(MATRIX *mp);
void GsSetLsMatrix(MATRIX *mp);
void GsMulCoord0(MATRIX *m1, MATRIX *m2, MATRIX *m3);
void GsMulCoord2(MATRIX *m1, MATRIX *m2);
void GsMulCoord3(MATRIX *m1, MATRIX *m2);
int GsSetRefView2(GsRVIEW2 *pv);
int GsSetView2(GsVIEW2 *pv);
void GsSetProjection(long h);
void GsSetOrign(long x, long y);
void GsSetOffset(long x, long y);
int GsSetFlatLight(int id, GsF_LIGHT *lt);
void GsSetLightMode(int mode);
void GsSetAmbient(long r, long g, long b);
void GsSetFogParam(GsFOGPARAM *fogparm);
void GsSetNearClip(long nearClip);
void GsSetFarClip(long farClip);

#endif
