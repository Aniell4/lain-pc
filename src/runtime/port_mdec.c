/* A software MDEC behind LIBPRESS's DecDCT* calls, for the PC port.
 *
 * The decoding follows the hardware: run/level codes dequantised with the quantisation tables
 * (libpress's defaults, src/lib/press/libpress.c), an IDCT with its scaled cosine table, and the
 * YCbCr -> RGB conversion, a macroblock (Cr, Cb, Y1-Y4) at a time, out as 15- or 24-bit pixels.
 *
 * Timing: DecDCTout decodes at once. On the console its completion callback comes later, from the
 * DMA interrupt, and the movie player's callback (LoadDecodedSlice) starts the next column's
 * DecDCTout before uploading the column just decoded. So callbacks here never nest: a callback
 * that calls DecDCTout has its own completion run after it returns, from the loop in DecDCTout. */
#include <sys/types.h>
#include <string.h>

void PortCost(double us);
void PortCostMdec(double us);

#define MDEC_CMD_DEPTH16 0x08000000
#define MDEC_CMD_STP     0x02000000
#define MDEC_EOB         0xfe00

static const unsigned char kDefaultIq[64] = {
    2, 16, 16, 19, 16, 19, 22, 22, 22, 22, 22, 22, 26, 24, 26, 27,
    27, 27, 26, 26, 26, 26, 27, 27, 27, 29, 29, 29, 34, 34, 34, 29,
    29, 29, 27, 27, 29, 29, 32, 32, 34, 34, 37, 38, 37, 35, 35, 34,
    35, 38, 38, 40, 40, 40, 48, 48, 46, 46, 56, 56, 58, 69, 69, 83,
};

static const short kDefaultIdct[64] = {
    23170, 23170, 23170, 23170, 23170, 23170, 23170, 23170,
    32138, 27245, 18204, 6392, -6393, -18205, -27246, -32139,
    30273, 12539, -12540, -30274, -30274, -12540, 12539, 30273,
    27245, -6393, -32139, -18205, 18204, 32138, 6392, -27246,
    23170, -23171, -23171, 23170, 23170, -23171, -23171, 23170,
    18204, -32139, 6392, 27245, -27246, -6393, 32138, -18205,
    12539, -30274, 30273, -12540, -12540, 30273, -30274, 12539,
    6392, -18205, 27245, -32139, 32138, -27246, 18204, -6393,
};

/* zigzag position -> raster position */
static const unsigned char kZagZig[64] = {
    0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5,
    12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63,
};

static struct {
    unsigned char iq_y[64], iq_c[64];
    short idct[64];
    const unsigned short *in, *in_end;
    int depth24, stp;
    /* a macroblock decoded but only partly handed out */
    unsigned char pending[16 * 16 * 3];
    int pending_bytes, pending_pos;
    void (*callback)(void);
    int callback_due, in_callback;
} M;

static int sext10(int v)
{
    return (v & 0x200) ? v - 0x400 : v;
}

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

/* One 8x8 block. Returns 0 once the input is spent. */
static int decode_block(short *blk, const unsigned char *iq)
{
    int k, q, val;
    unsigned short n;

    memset(blk, 0, 64 * sizeof(short));
    do {
        if (M.in >= M.in_end)
            return 0;
        n = *M.in++;
    } while (n == MDEC_EOB);
    k = 0;
    q = (n >> 10) & 0x3f;
    val = q ? sext10(n & 0x3ff) * iq[0] : sext10(n & 0x3ff) * 2;
    val = clampi(val, -0x400, 0x3ff);
    blk[q ? kZagZig[0] : 0] = (short)val;
    while (M.in < M.in_end) {
        n = *M.in++;
        k += ((n >> 10) & 0x3f) + 1;
        if (k < 64) {
            val = q ? (sext10(n & 0x3ff) * iq[k] * q + 4) / 8 : sext10(n & 0x3ff) * 2;
            val = clampi(val, -0x400, 0x3ff);
            blk[q ? kZagZig[k] : k] = (short)val;
        }
        if (k >= 63)
            break;
    }
    /* the IDCT, with the hardware's scaled table */
    {
        long long tmp[64];
        int x, y, u;
        for (x = 0; x < 8; x++)
            for (y = 0; y < 8; y++) {
                long long sum = 0;
                for (u = 0; u < 8; u++)
                    sum += (long long)blk[u * 8 + x] * M.idct[u * 8 + y];
                tmp[x + y * 8] = sum;
            }
        for (x = 0; x < 8; x++)
            for (y = 0; y < 8; y++) {
                long long sum = 0;
                for (u = 0; u < 8; u++)
                    sum += tmp[u + y * 8] * M.idct[u * 8 + x];
                blk[x + y * 8] = (short)clampi((int)((sum >> 32) + ((sum >> 31) & 1)), -128, 127);
            }
    }
    return 1;
}

/* Decodes one macroblock into M.pending. Returns 0 once the input is spent. */
static int decode_macroblock(void)
{
    short cr[64], cb[64], y[4][64];
    int i, px, py;

    if (!decode_block(cr, M.iq_c) || !decode_block(cb, M.iq_c))
        return 0;
    for (i = 0; i < 4; i++)
        if (!decode_block(y[i], M.iq_y))
            return 0;
    for (py = 0; py < 16; py++)
        for (px = 0; px < 16; px++) {
            int c = (px >> 1) + (py >> 1) * 8;
            int R = cr[c], B = cb[c];
            int G = (int)(-0.3437f * B + -0.7143f * R);
            int Y = y[(py >> 3) * 2 + (px >> 3)][(px & 7) + (py & 7) * 8];
            int r, g, b;
            R = (int)(1.402f * R);
            B = (int)(1.772f * B);
            r = clampi(Y + R, -128, 127) + 128;
            g = clampi(Y + G, -128, 127) + 128;
            b = clampi(Y + B, -128, 127) + 128;
            if (M.depth24) {
                unsigned char *p = &M.pending[(py * 16 + px) * 3];
                p[0] = r;
                p[1] = g;
                p[2] = b;
            } else {
                unsigned short v = (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | (M.stp ? 0x8000 : 0);
                ((unsigned short *)M.pending)[py * 16 + px] = v;
            }
        }
    M.pending_bytes = M.depth24 ? 16 * 16 * 3 : 16 * 16 * 2;
    M.pending_pos = 0;
    /* Clips (mode 0, no STP) are masked by the CPU column by column after the MDEC; movies (STP set,
     * or 24-bit) go straight to video memory, and the MDEC works while the CPU unpacks the next one. */
    if (M.depth24 || M.stp)
        PortCostMdec(60.0);
    else
        PortCost(250.0);
    return 1;
}

void DecDCTReset(int mode)
{
    if (mode == 0) {
        memcpy(M.iq_y, kDefaultIq, 64);
        memcpy(M.iq_c, kDefaultIq, 64);
        memcpy(M.idct, kDefaultIdct, sizeof(M.idct));
    }
    M.in = M.in_end = 0;
    M.pending_bytes = M.pending_pos = 0;
}

void DecDCTin(u_long *buf, int mode)
{
    if (mode & 1)
        *buf &= ~MDEC_CMD_DEPTH16;
    else
        *buf |= MDEC_CMD_DEPTH16;
    if (mode & 2)
        *buf |= MDEC_CMD_STP;
    else
        *buf &= ~MDEC_CMD_STP;
    M.depth24 = !(*buf & MDEC_CMD_DEPTH16);
    M.stp = (*buf & MDEC_CMD_STP) != 0;
    /* the header's low half counts the words of codes that follow */
    M.in = (const unsigned short *)(buf + 1);
    M.in_end = M.in + 2 * (*(u_short *)buf);
    M.pending_bytes = M.pending_pos = 0;
}

void DecDCTout(u_long *buf, int size)
{
    unsigned char *out = (unsigned char *)buf;
    int want = size * 4;

    while (want > 0) {
        int n;
        if (M.pending_pos >= M.pending_bytes && !decode_macroblock()) {
            memset(out, 0, want);
            break;
        }
        n = M.pending_bytes - M.pending_pos;
        if (n > want)
            n = want;
        memcpy(out, M.pending + M.pending_pos, n);
        M.pending_pos += n;
        out += n;
        want -= n;
    }

    M.callback_due = 1;
    if (M.in_callback)
        return;
    while (M.callback_due && M.callback) {
        M.callback_due = 0;
        M.in_callback = 1;
        M.callback();
        M.in_callback = 0;
    }
    M.callback_due = 0;
}

int DecDCToutSync(int mode)
{
    return 0;
}

int DecDCTinSync(int mode)
{
    return 0;
}

int DecDCToutCallback(void (*func)())
{
    void (*old)(void) = M.callback;
    M.callback = (void (*)(void))func;
    return (int)(long)old;
}

int DecDCTinCallback(void (*func)())
{
    return 0;
}

int DecDCTBufSize(u_long *bs)
{
    return *(u_short *)bs;
}
