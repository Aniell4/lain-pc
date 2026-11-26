/* NITR-BS REV1.3's UnpackNitrBsFrame (src/lib/nitrbs/DECODE.s), decompiled to C for the PC port.
 *
 * The bitstream is read most significant bit first, byte by byte, after the frame's first word
 * (its count of MDEC halfwords). Each block opens with a ten-bit DC level tagged with the
 * chrominance or luminance quantiser; its AC coefficients are a variable-length code whose
 * prefixes index gSignedRunLevelCodes (built by BuildSignedRunLevelCodes from 111 codes, then
 * the same codes negated), with an MPEG-1-style escape and "10" ending the block. A macroblock is
 * two chrominance blocks and four luminance blocks. The output is the MDEC command buffer:
 * a header word, the codes, padded with end codes to a multiple of 64 halfwords. */
#include <sys/types.h>

void PortCostUnpack(double us);

#define VLC_CODE_COUNT 111
#define MDEC_HEADER_HI 0x3800
#define MDEC_EOB 0xfe00

extern unsigned short gSignedRunLevelCodes[222];
extern unsigned short gChromaQuant, gLumaQuant;

const unsigned long gNitrBsBitMasks[32] = {
    0x00000001, 0x00000003, 0x00000007, 0x0000000f, 0x0000001f, 0x0000003f, 0x0000007f, 0x000000ff,
    0x000001ff, 0x000003ff, 0x000007ff, 0x00000fff, 0x00001fff, 0x00003fff, 0x00007fff, 0x0000ffff,
    0x0001ffff, 0x0003ffff, 0x0007ffff, 0x000fffff, 0x001fffff, 0x003fffff, 0x007fffff, 0x00ffffff,
    0x01ffffff, 0x03ffffff, 0x07ffffff, 0x0fffffff, 0x1fffffff, 0x3fffffff, 0x7fffffff, 0xffffffff,
};

/* The movies' code table (the clips' is gRunLevelCodes in src/clip.c). */
unsigned short gNitrBsRunLevelCodes[255] = {
    0x0001, 0x0002, 0x0401, 0x0003, 0x0004, 0x0801, 0x0005, 0x0006,
    0x0c01, 0x0402, 0x0007, 0x0008, 0x1001, 0x0009, 0x1401, 0x000a,
    0x000b, 0x0403, 0x1801, 0x000c, 0x000d, 0x1c01, 0x000e, 0x000f,
    0x0802, 0x2001, 0x0404, 0x0010, 0x0011, 0x2401, 0x0012, 0x0013,
    0x0405, 0x0014, 0x2801, 0x0015, 0x0c02, 0x3001, 0x0017, 0x0016,
    0x2c01, 0x0018, 0x001c, 0x0019, 0x0406, 0x0803, 0x001b, 0x001a,
    0x3401, 0x001d, 0x0407, 0x1002, 0x001f, 0x001e, 0x3801, 0x0020,
    0x0021, 0x0408, 0x0023, 0x0022, 0x1402, 0x0024, 0x0025, 0x0804,
    0x0409, 0x0418, 0x0026, 0x3c01, 0x0027, 0x0c03, 0x1c03, 0x0028,
    0x0029, 0x002a, 0x002b, 0x040a, 0x002c, 0x1802, 0x002d, 0x002f,
    0x002e, 0x4001, 0x0805, 0x0030, 0x040b, 0x0031, 0x0033, 0x0032,
    0x1c02, 0x0034, 0x1003, 0x0035, 0x4401, 0x040c, 0x0037, 0x0036,
    0x0038, 0x0039, 0x5401, 0x003a, 0x0c04, 0x040d, 0x5c01, 0x2002,
    0x003b, 0x0806, 0x4c01, 0x003c, 0x2402, 0x6001, 0x4801, 0x003d,
    0x040e, 0x5001, 0x003e, 0x0040, 0x003f, 0x1403, 0x0041, 0x6401,
    0x0042, 0x5801, 0x0043, 0x040f, 0x3402, 0x0044, 0x0045, 0x0807,
    0x0046, 0x0047, 0x1004, 0x0410, 0x0048, 0x0c05, 0x0049, 0x0411,
    0x004a, 0x1803, 0x004b, 0x3403, 0x2c02, 0x0808, 0x0413, 0x004c,
    0x2802, 0x6801, 0x004d, 0x004e, 0x0412, 0x004f, 0x0c06, 0x0417,
    0x0050, 0x0051, 0x1404, 0x0053, 0x0052, 0x2403, 0x0809, 0x0054,
    0x3002, 0x0414, 0x0055, 0x0056, 0x7801, 0x0057, 0x1005, 0x0058,
    0x2003, 0x0415, 0x0059, 0x1c04, 0x005a, 0x0419, 0x7001, 0x080a,
    0x005b, 0x005c, 0x6c01, 0x0416, 0x0c07, 0x0060, 0x1804, 0x0061,
    0x005e, 0x005d, 0x2404, 0x0063, 0x005f, 0x0064, 0x0062, 0x0065,
    0x080b, 0x1405, 0x7401, 0x0066, 0x0067, 0x041a, 0x0c08, 0x0068,
    0x3404, 0x0069, 0x006a, 0x2405, 0x041b, 0x3414, 0x006b, 0x1006,
    0x2004, 0x080c, 0x2406, 0x041c, 0x006c, 0x7c01, 0x2803, 0x3415,
    0x2408, 0x006d, 0x3802, 0x006e, 0x041d, 0x080d, 0x006f, 0x1805,
    0x041e, 0x0070, 0x2c03, 0x0c09, 0x8001, 0x1007, 0x0071, 0x3003,
    0x1c05, 0x1406, 0x3405, 0x0072, 0x080e, 0x1806, 0x0074, 0x041f,
    0x0077, 0x2409, 0x240a, 0x0073, 0x0075, 0x2407, 0x2005, 0x0076,
    0x007a, 0x0c0e, 0x0078, 0x3406, 0x007b, 0x0c0a, 0x080f,
};

typedef struct {
    const unsigned char *data;
    unsigned long pos; /* bits consumed */
} BitReader;

static unsigned int read_bits(BitReader *br, int n)
{
    unsigned int v = 0;
    while (n--) {
        v = (v << 1) | ((br->data[br->pos >> 3] >> (7 - (br->pos & 7))) & 1);
        br->pos++;
    }
    return v;
}

static void unread_bits(BitReader *br, int n)
{
    br->pos -= n;
}

static unsigned short code(int idx, int negative)
{
    return gSignedRunLevelCodes[idx + (negative ? VLC_CODE_COUNT : 0)];
}

/* One block's AC codes up to and including its end code. Returns the halfwords written. */
static unsigned short *decode_ac(BitReader *br, unsigned short *out, long *left)
{
    for (;;) {
        unsigned int v = read_bits(br, 8);
        (*left)--;
        if (v == 0) {
            unsigned int w = read_bits(br, 8);
            if (w & 0x80) {                         /* 0000 0000 1xxx xs */
                *out++ = code(((w >> 3) & 0xf) + 47, w & 4);
                unread_bits(br, 2);
            } else if (w & 0x40) {                  /* 0000 0000 01xx xxs */
                *out++ = code(((w >> 2) & 0xf) + 63, w & 2);
                unread_bits(br, 1);
            } else if (w & 0x20) {                  /* 0000 0000 001x xxxs */
                *out++ = code(((w >> 1) & 0xf) + 79, w & 1);
            } else {                                /* 0000 0000 000x xxxx s */
                int idx = (w & 0xf) + 95;
                *out++ = code(idx, read_bits(br, 1));
            }
        } else if (v & 0x80) {
            if (!(v & 0x40)) {                      /* 10: end of block */
                *out++ = MDEC_EOB;
                unread_bits(br, 6);
                return out;
            }
            *out++ = code(0, v & 0x20);             /* 11s */
            unread_bits(br, 5);
        } else if (v & 0x40) {
            if (v & 0x20) {                         /* 011s */
                *out++ = code(1, v & 0x10);
                unread_bits(br, 4);
            } else {                                /* 010xs */
                *out++ = code(((v >> 4) & 3) + 2, v & 8);
                unread_bits(br, 3);
            }
        } else if (v & 0x20) {
            if ((v & 0x18) == 0) {                  /* 0010 0xxx s */
                int idx = (v & 7) + 15;
                *out++ = code(idx, read_bits(br, 1));
            } else {                                /* 001x xs */
                *out++ = code(((v >> 3) & 3) + 3, v & 4);
                unread_bits(br, 2);
            }
        } else if (v & 0x10) {                      /* 0001 xxs */
            *out++ = code(((v >> 2) & 3) + 7, v & 2);
            unread_bits(br, 1);
        } else if ((v & 0xe) == 0) {                /* 0000 0001 xxxx s */
            unsigned int r = read_bits(br, 5);
            *out++ = code((r >> 1) + 31, r & 1);
        } else if (v & 8) {                         /* 0000 1xxs */
            *out++ = code(((v >> 1) & 3) + 11, v & 1);
        } else if (v & 4) {                         /* 0000 01: escape, 6 run bits and a level */
            unsigned int t = ((v & 3) << 12) | read_bits(br, 12);
            unsigned int run = t >> 8;
            int level = t & 0xff;
            if (level == 0)
                level = read_bits(br, 8);
            else if (level == 128)
                level = (int)read_bits(br, 8) - 256;
            else if (level & 0x80)
                level |= ~0xff;
            *out++ = (unsigned short)((level & 0x3ff) | (run << 10));
        } else {                                    /* 0000 001x xxs */
            unsigned int t = ((v & 1) << 3) | read_bits(br, 3);
            *out++ = code((t >> 1) + 23, t & 1);
        }
    }
}

int UnpackNitrBsFrame(unsigned long *input, unsigned long *output)
{
    long count = (long)input[0];
    long padded = (count & 0x3f) ? count - (count & 0x3f) + 64 : count;
    unsigned short *out = (unsigned short *)output;
    unsigned short chroma = gChromaQuant << 10, luma = gLumaQuant << 10;
    BitReader br;
    long left = count;
    long i;

    br.data = (const unsigned char *)(input + 1);
    br.pos = 0;
    out[0] = (unsigned short)(padded >> 1);
    out[1] = MDEC_HEADER_HI;
    out += 2;
    do {
        int b;
        for (b = 0; b < 6; b++) {
            *out++ = (read_bits(&br, 10) & 0x3ff) | (b < 2 ? chroma : luma);
            left--;
            out = decode_ac(&br, out, &left);
        }
    } while (left > 0);
    for (i = 0; i < padded - count; i++)
        *out++ = MDEC_EOB;
    PortCostUnpack(count * 1.5);
    return 0;
}
