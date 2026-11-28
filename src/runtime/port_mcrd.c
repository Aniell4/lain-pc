/* libmcrd, the memory card library, over a card image file.
 *
 * The card is a raw 128 KB PlayStation memory card image (.mcr, as DuckStation, ePSXe and
 * mednafen read and write): sixteen 8 KB blocks, the first holding the "MC" header and the
 * directory. Lain keeps one one-block file on it, BISLPS-01603LAINdata, so a save made here can
 * be copied to an emulator's card and back.
 *
 * The image lives at $LAIN_MEMCARD, or by default at $XDG_DATA_HOME/lain-pc/card1.mcr
 * (~/.local/share/lain-pc/card1.mcr). A missing image is created formatted and empty, like a
 * fresh card in the slot. Each write goes back to disk at once, through a temporary file renamed
 * over the old one, so a crash can't leave half a card.
 *
 * The asynchronous calls (accept, exist, reads and writes) finish after about as long as the
 * card took on the console, and MemCardSync reports them as libmcrd did: 0 while one runs, 1
 * once when it has finished (its result in *rslt), -1 when none is registered. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <SDL.h>

#define McFuncExist 1
#define McFuncAccept 2
#define McFuncReadFile 3
#define McFuncWriteFile 4
#define McFuncReadData 5
#define McFuncWriteData 6

#define McErrNone 0
#define McErrCardNotExist 1
#define McErrCardInvalid 2
#define McErrNewCard 3
#define McErrNotFormat 4
#define McErrFileNotExist 5
#define McErrAlreadyExist 6
#define McErrBlockFull 7

#define CARD_SIZE (128 * 1024)
#define BLOCK_SIZE 8192
#define FRAME 128
#define BLOCKS 15 /* data blocks 1-15; block 0 is the directory */

#define DIR_FREE 0xa0
#define DIR_FIRST 0x51
#define DIR_MIDDLE 0x52
#define DIR_LAST 0x53

typedef void (*MemCB)(long cmds, long result);

static struct {
    int started;
    int loaded;
    int invalid; /* the image exists but isn't a 128 KB card */
    int seen;    /* the first accept after start answers McErrNewCard, as a newly inserted card */
    char path[1024];
    unsigned char card[CARD_SIZE];

    int open;    /* the open file's first block, 1-15, or 0 */
    int open_flag;

    int pending; /* an asynchronous call is running */
    int done;    /* it has finished and not yet been reported */
    int cmd, result;
    Uint32 until;
    MemCB callback;
} C;

static unsigned char *frame(int block, int n)
{
    return C.card + block * BLOCK_SIZE + n * FRAME;
}

static void checksum(unsigned char *f)
{
    unsigned char x = 0;
    int i;
    for (i = 0; i < FRAME - 1; i++)
        x ^= f[i];
    f[FRAME - 1] = x;
}

static void put32(unsigned char *p, unsigned v)
{
    p[0] = v;
    p[1] = v >> 8;
    p[2] = v >> 16;
    p[3] = v >> 24;
}

static unsigned get32(const unsigned char *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24;
}

static void format_image(void)
{
    int i;
    memset(C.card, 0, sizeof C.card);
    frame(0, 0)[0] = 'M';
    frame(0, 0)[1] = 'C';
    checksum(frame(0, 0));
    for (i = 1; i <= BLOCKS; i++) {
        unsigned char *f = frame(0, i);
        put32(f, DIR_FREE);
        f[8] = f[9] = 0xff;
        checksum(f);
    }
    for (i = 16; i < 36; i++) { /* the broken-frame list, empty */
        unsigned char *f = frame(0, i);
        put32(f, 0xffffffff);
        f[8] = f[9] = 0xff;
        checksum(f);
    }
    memcpy(frame(0, 63), frame(0, 0), FRAME);
}

static void default_path(void)
{
    const char *env = getenv("LAIN_MEMCARD");
    const char *base = getenv("XDG_DATA_HOME");
    char dir[900];

    if (env && *env) {
        snprintf(C.path, sizeof C.path, "%s", env);
        return;
    }
    if (base && *base) {
        snprintf(dir, sizeof dir, "%s/lain-pc", base);
    } else {
        const char *home = getenv("HOME");
        snprintf(dir, sizeof dir, "%s/.local/share", home ? home : ".");
        mkdir(dir, 0755);
        snprintf(dir, sizeof dir, "%s/.local/share/lain-pc", home ? home : ".");
    }
    mkdir(dir, 0755);
    snprintf(C.path, sizeof C.path, "%s/card1.mcr", dir);
}

static int save_image(void)
{
    char tmp[1100];
    FILE *f;

    snprintf(tmp, sizeof tmp, "%s.tmp", C.path);
    f = fopen(tmp, "wb");
    if (!f) {
        fprintf(stderr, "lain-pc: can't write the memory card %s: %s\n", tmp, strerror(errno));
        return 0;
    }
    if (fwrite(C.card, 1, sizeof C.card, f) != sizeof C.card || fclose(f) != 0) {
        fprintf(stderr, "lain-pc: can't write the memory card %s\n", tmp);
        remove(tmp);
        return 0;
    }
    if (rename(tmp, C.path) != 0) {
        fprintf(stderr, "lain-pc: can't replace the memory card %s: %s\n", C.path, strerror(errno));
        return 0;
    }
    return 1;
}

static void load_image(void)
{
    FILE *f;
    long size;

    if (C.loaded)
        return;
    C.loaded = 1;
    default_path();
    f = fopen(C.path, "rb");
    if (!f) {
        format_image();
        fprintf(stderr, "lain-pc: new memory card at %s\n", C.path);
        save_image();
        return;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size != CARD_SIZE || fread(C.card, 1, CARD_SIZE, f) != CARD_SIZE) {
        fprintf(stderr, "lain-pc: %s is not a 128 KB memory card image; it is left alone\n", C.path);
        C.invalid = 1;
    } else {
        fprintf(stderr, "lain-pc: memory card %s\n", C.path);
    }
    fclose(f);
}

static int formatted(void)
{
    return C.card[0] == 'M' && C.card[1] == 'C';
}

static int find_file(const char *name)
{
    int i;
    for (i = 1; i <= BLOCKS; i++) {
        unsigned char *f = frame(0, i);
        if ((get32(f) & 0xff) == DIR_FIRST && strncmp((char *)f + 10, name, 20) == 0)
            return i;
    }
    return 0;
}

/* the card's answer to a call on channel 0; other channels have no card */
static int card_state(int chan)
{
    if (chan != 0)
        return McErrCardNotExist;
    load_image();
    if (C.invalid)
        return McErrCardInvalid;
    return formatted() ? McErrNone : McErrNotFormat;
}

static int start(int cmd, int result, int ms)
{
    if (!C.started || C.pending)
        return 0;
    C.pending = 1;
    C.done = 0;
    C.cmd = cmd;
    C.result = result;
    C.until = SDL_GetTicks() + ms;
    return 1;
}

static void poll(void)
{
    if (C.pending && SDL_TICKS_PASSED(SDL_GetTicks(), C.until)) {
        C.pending = 0;
        C.done = 1;
        if (C.callback)
            C.callback(C.cmd, C.result);
    }
}

void MemCardInit(int val)
{
    (void)val;
    C.started = 0;
    C.open = 0;
    C.pending = C.done = 0;
    C.callback = NULL;
}

void MemCardEnd(void)
{
}

void MemCardStart(void)
{
    C.started = 1;
}

void MemCardStop(void)
{
    C.started = 0;
}

int MemCardExist(int chan)
{
    int r = card_state(chan);
    if (r == McErrNone || r == McErrNotFormat)
        r = C.seen ? McErrNone : McErrNewCard;
    return start(McFuncExist, r, 20);
}

int MemCardAccept(int chan)
{
    int r = card_state(chan);
    if (r == McErrNone && !C.seen) {
        r = McErrNewCard;
        C.seen = 1;
    }
    return start(McFuncAccept, r, 30);
}

int MemCardOpen(int chan, char *file, int flag)
{
    int r = card_state(chan);
    int block;
    if (r != McErrNone)
        return r;
    block = find_file(file);
    if (!block)
        return McErrFileNotExist;
    C.open = block;
    C.open_flag = flag;
    return McErrNone;
}

void MemCardClose(void)
{
    C.open = 0;
}

/* copies between memory and the open file's chain of blocks; writes go to disk */
static int transfer(int first, unsigned char *mem, int ofs, int bytes, int write)
{
    int block = first;
    while (bytes > 0 && block >= 1 && block <= BLOCKS) {
        if (ofs < BLOCK_SIZE) {
            int n = BLOCK_SIZE - ofs < bytes ? BLOCK_SIZE - ofs : bytes;
            unsigned char *p = C.card + block * BLOCK_SIZE + ofs;
            if (write)
                memcpy(p, mem, n);
            else
                memcpy(mem, p, n);
            mem += n;
            bytes -= n;
            ofs = 0;
        } else {
            ofs -= BLOCK_SIZE;
        }
        {
            unsigned next = frame(0, block)[8] | frame(0, block)[9] << 8;
            block = next == 0xffff ? 0 : (int)next + 1;
        }
    }
    if (bytes > 0)
        return McErrFileNotExist;
    if (write && !save_image())
        return McErrCardNotExist;
    return McErrNone;
}

/* the card moved about 128 bytes in 15 ms */
static int card_ms(int bytes)
{
    return 20 + bytes / 128 * 15;
}

int MemCardReadData(unsigned int *adrs, int ofs, int bytes)
{
    int r = C.open ? transfer(C.open, (unsigned char *)adrs, ofs, bytes, 0) : McErrFileNotExist;
    return start(McFuncReadData, r, card_ms(bytes));
}

int MemCardWriteData(unsigned int *adrs, int ofs, int bytes)
{
    int r = C.open && C.open_flag == 2 ? transfer(C.open, (unsigned char *)adrs, ofs, bytes, 1) : McErrFileNotExist;
    return start(McFuncWriteData, r, card_ms(bytes));
}

int MemCardReadFile(int chan, char *file, unsigned int *adrs, int ofs, int bytes)
{
    int r = card_state(chan);
    int block = r == McErrNone ? find_file(file) : 0;
    if (r == McErrNone)
        r = block ? transfer(block, (unsigned char *)adrs, ofs, bytes, 0) : McErrFileNotExist;
    return start(McFuncReadFile, r, card_ms(bytes));
}

int MemCardWriteFile(int chan, char *file, unsigned int *adrs, int ofs, int bytes)
{
    int r = card_state(chan);
    int block = r == McErrNone ? find_file(file) : 0;
    if (r == McErrNone)
        r = block ? transfer(block, (unsigned char *)adrs, ofs, bytes, 1) : McErrFileNotExist;
    return start(McFuncWriteFile, r, card_ms(bytes));
}

int MemCardCreateFile(int chan, char *file, int blocks)
{
    int r = card_state(chan);
    int free_blocks[BLOCKS];
    int n = 0, i;

    if (r != McErrNone)
        return r;
    if (find_file(file))
        return McErrAlreadyExist;
    if (blocks < 1)
        blocks = 1;
    for (i = 1; i <= BLOCKS && n < blocks; i++)
        if ((get32(frame(0, i)) & 0xf0) == DIR_FREE)
            free_blocks[n++] = i;
    if (n < blocks)
        return McErrBlockFull;
    for (i = 0; i < n; i++) {
        unsigned char *f = frame(0, free_blocks[i]);
        memset(f, 0, FRAME);
        put32(f, n == 1 ? DIR_FIRST : i == 0 ? DIR_FIRST : i == n - 1 ? DIR_LAST : DIR_MIDDLE);
        if (i == 0) {
            put32(f + 4, blocks * BLOCK_SIZE);
            strncpy((char *)f + 10, file, 20);
        }
        if (i < n - 1) {
            f[8] = (free_blocks[i + 1] - 1) & 0xff;
            f[9] = 0;
        } else {
            f[8] = f[9] = 0xff;
        }
        checksum(f);
        memset(C.card + free_blocks[i] * BLOCK_SIZE, 0, BLOCK_SIZE);
    }
    return save_image() ? McErrNone : McErrCardNotExist;
}

int MemCardDeleteFile(int chan, char *file)
{
    int r = card_state(chan);
    int block;
    if (r != McErrNone)
        return r;
    block = find_file(file);
    if (!block)
        return McErrFileNotExist;
    while (block >= 1 && block <= BLOCKS) {
        unsigned char *f = frame(0, block);
        unsigned next = f[8] | f[9] << 8;
        f[0] = (f[0] & 0x0f) | DIR_FREE; /* deleted, as the BIOS marks it */
        checksum(f);
        block = next == 0xffff ? 0 : (int)next + 1;
    }
    return save_image() ? McErrNone : McErrCardNotExist;
}

int MemCardFormat(int chan)
{
    if (chan != 0)
        return McErrCardNotExist;
    load_image();
    format_image();
    C.invalid = 0;
    return save_image() ? McErrNone : McErrCardNotExist;
}

int MemCardUnformat(int chan)
{
    if (chan != 0)
        return McErrCardNotExist;
    load_image();
    memset(C.card, 0, FRAME);
    return save_image() ? McErrNone : McErrCardNotExist;
}

int MemCardSync(int mode, int *cmds, int *rslt)
{
    poll();
    if (mode == 0) {
        while (C.pending) {
            SDL_Delay(1);
            poll();
        }
    }
    if (C.pending)
        return 0;
    if (!C.done)
        return -1;
    C.done = 0;
    if (cmds)
        *cmds = C.cmd;
    if (rslt)
        *rslt = C.result;
    return 1;
}

MemCB MemCardCallback(MemCB func)
{
    MemCB old = C.callback;
    C.callback = func;
    return old;
}

struct DIRENTRY;
int MemCardGetDirentry(int chan, char *name, struct DIRENTRY *dir, int *files, int ofs, int max)
{
    /* Lain never lists the card */
    (void)chan, (void)name, (void)dir, (void)ofs, (void)max;
    if (files)
        *files = 0;
    return McErrNone;
}
