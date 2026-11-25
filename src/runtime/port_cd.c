/* LIBCD for the PC port: an emulated CD-ROM drive over the player's own raw disc images.
 *
 *  - The drive runs on its own thread, at the console's sector rate (75 sectors/s, 150 at
 *    double speed), and delivers completion and data-ready "interrupts" through the game's
 *    CdSyncCallback/CdReadyCallback under g_intrMutex, as the console's interrupt would.
 *  - Real-time ADPCM (CdlModeRT): XA audio sectors that pass the channel filter are decoded
 *    and played (port_xa.c) instead of being handed to the CPU.
 *  - Sony's streaming library (StSetRing ... StGetNext) gathers the video sectors of a .STR
 *    movie into whole frames.
 *  - The disc swap: when the disc-change screen polls the lid, the lid opens, the other image
 *    goes in, and the lid closes.
 *
 * Images: raw MODE2/2352, the paths set by PortCdSetImages (from the command line). */
#include <sys/types.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include <libcd.h>

#define RAW_SECTOR 2352
#define PREGAP 150

extern SDL_mutex *g_intrMutex;
void PortXaDecodeSector(const unsigned char *raw);
void PortXaReset(void);
void PortXaFlush(void);

/* ---- disc images ---- */
static FILE *sImage[2];
static int sDisc;           /* the image in the drive */
static long sImageSectors[2];

int PortCdSetImages(const char *disc1, const char *disc2)
{
    int i;
    const char *path[2] = {disc1, disc2};
    for (i = 0; i < 2; i++) {
        if (!path[i])
            continue;
        sImage[i] = fopen(path[i], "rb");
        if (!sImage[i]) {
            fprintf(stderr, "lain-pc: can't open disc image %s\n", path[i]);
            return 0;
        }
        fseek(sImage[i], 0, SEEK_END);
        sImageSectors[i] = ftell(sImage[i]) / RAW_SECTOR;
    }
    sDisc = sImage[0] ? 0 : 1;
    return sImage[0] || sImage[1];
}

static int read_raw(int lba, unsigned char *out)
{
    FILE *f = sImage[sDisc];
    if (!f || lba < 0 || lba >= sImageSectors[sDisc])
        return 0;
    fseek(f, (long)lba * RAW_SECTOR, SEEK_SET);
    return fread(out, 1, RAW_SECTOR, f) == RAW_SECTOR;
}

/* ---- positions ---- */
static int bcd2i(u_char b) { return (b >> 4) * 10 + (b & 15); }
static u_char i2bcd(int i) { return (u_char)(((i / 10) << 4) | (i % 10)); }

CdlLOC *CdIntToPos(int i, CdlLOC *p)
{
    i += PREGAP;
    p->minute = i2bcd(i / (75 * 60));
    p->second = i2bcd((i / 75) % 60);
    p->sector = i2bcd(i % 75);
    return p;
}

int CdPosToInt(CdlLOC *p)
{
    return (bcd2i(p->minute) * 60 + bcd2i(p->second)) * 75 + bcd2i(p->sector) - PREGAP;
}

/* ---- ISO 9660 ---- */
static int iso_user_data(int lba, unsigned char *out2048)
{
    unsigned char raw[RAW_SECTOR];
    if (!read_raw(lba, raw))
        return 0;
    memcpy(out2048, raw + 24, 2048);
    return 1;
}

static int iso_find(const char *dir_path, int dir_lba, int dir_size, const char *name, int *lba, int *size)
{
    unsigned char sec[2048];
    int off, s;
    for (s = 0; s < (dir_size + 2047) / 2048; s++) {
        if (!iso_user_data(dir_lba + s, sec))
            return 0;
        for (off = 0; off < 2048 && sec[off];) {
            int len = sec[off], nlen = sec[off + 32];
            char rec[64];
            if (nlen > 63)
                nlen = 63;
            memcpy(rec, sec + off + 33, nlen);
            rec[nlen] = 0;
            if (!strcasecmp(rec, name)) {
                *lba = sec[off + 2] | sec[off + 3] << 8 | sec[off + 4] << 16 | sec[off + 5] << 24;
                *size = sec[off + 10] | sec[off + 11] << 8 | sec[off + 12] << 16 | sec[off + 13] << 24;
                return 1;
            }
            off += len;
        }
    }
    return 0;
}

CdlFILE *CdSearchFile(CdlFILE *fp, char *name)
{
    unsigned char pvd[2048];
    int lba, size;
    char path[128], comp[64];
    const char *p, *base;

    if (!iso_user_data(16, pvd))
        return 0;
    lba = pvd[156 + 2] | pvd[156 + 3] << 8 | pvd[156 + 4] << 16 | pvd[156 + 5] << 24;
    size = pvd[156 + 10] | pvd[156 + 11] << 8 | pvd[156 + 12] << 16 | pvd[156 + 13] << 24;
    snprintf(path, sizeof path, "%s", name);
    p = path;
    while (*p == '\\' || *p == '/')
        p++;
    while (*p) {
        int n = 0;
        while (*p && *p != '\\' && *p != '/' && n < 63)
            comp[n++] = *p++;
        comp[n] = 0;
        while (*p == '\\' || *p == '/')
            p++;
        if (!iso_find("", lba, size, comp, &lba, &size))
            return 0;
    }
    CdIntToPos(lba, &fp->pos);
    fp->size = size;
    base = strrchr(name, '\\');
    snprintf(fp->name, sizeof fp->name, "%s", base ? base + 1 : name);
    return fp;
}

/* ---- the drive ---- */
typedef struct {
    u_char com;
    u_char param[8];
    int blocking;
} Command;

static struct {
    SDL_Thread *thread;
    SDL_mutex *lock;          /* the drive's own state */
    volatile int quit;
    Command queue[16];
    int qhead, qtail;
    /* state */
    u_char mode;
    int stream;               /* CdRead2 with CdlModeStream: sectors go to the stream ring */
    CdlFILTER filter;
    int target;               /* Setloc */
    int pos;                  /* the next sector the head reads */
    int reading;
    u_char last_com;
    u_char status_extra;
    u_char result[8];
    volatile int complete;    /* the last command has completed */
    volatile int pending;     /* commands issued and not completed */
    double next_sector_ms;
    /* the sector the CPU reads with CdGetSector */
    unsigned char sector[RAW_SECTOR];
    int sector_len, sector_pos;
    /* lid */
    int lid_open;
    Uint32 lid_until;
    Uint32 last_nop;
} D;

static CdlCB sSyncCb, sReadyCb;

static u_char status_byte(void)
{
    u_char s = 0;
    if (D.lid_open)
        return CdlStatShellOpen;
    s |= CdlStatStandby;
    if (D.reading)
        s |= CdlStatRead;
    return s;
}

static void fire(CdlCB cb, u_char intr, u_char *result)
{
    if (!cb)
        return;
    SDL_LockMutex(g_intrMutex);
    cb(intr, result);
    SDL_UnlockMutex(g_intrMutex);
}

/* the stream ring (Sony's streaming library) */
#define ST_SLOTS 4 /* the program's ring is 32 sectors: three or four frames */
#define ST_PAYLOAD 2016
static struct {
    int active;
    u_int start_frame, end_frame;
    unsigned char *mem[ST_SLOTS];
    StHEADER header[ST_SLOTS];
    int state[ST_SLOTS];      /* 0 free, 1 filling, 2 complete, 3 handed out */
    int got[ST_SLOTS];
    u_int frame[ST_SLOTS];
    u_int order[ST_SLOTS];
    u_int seq;
} St;
u_int StCdIntrFlag;

static void stream_sector(const unsigned char *raw)
{
    const StHEADER *h = (const StHEADER *)(raw + 24);
    int i, slot = -1;

    if ((h->type & 0x7fff) != 1 || h->nSectors == 0 || h->nSectors > 64)
        return; /* not a video sector */
    if (h->frameCount < St.start_frame || h->frameCount > St.end_frame)
        return;
    for (i = 0; i < ST_SLOTS; i++)
        if (St.state[i] == 1 && St.frame[i] == h->frameCount)
            slot = i;
    if (slot < 0) {
        if (h->secCount != 0)
            return; /* the frame's start was missed */
        for (i = 0; i < ST_SLOTS; i++)
            if (St.state[i] == 0) {
                slot = i;
                break;
            }
        if (slot < 0)
            return; /* the ring is full: the sector is dropped, as on the console */
        St.state[slot] = 1;
        St.frame[slot] = h->frameCount;
        St.got[slot] = 0;
        St.header[slot] = *h;
    }
    if (!St.mem[slot])
        St.mem[slot] = malloc(64 * ST_PAYLOAD + 64);
    memcpy(St.mem[slot] + h->secCount * ST_PAYLOAD, raw + 24 + 32, ST_PAYLOAD);
    if (++St.got[slot] >= h->nSectors) {
        St.state[slot] = 2;
        St.order[slot] = St.seq++;
    }
}

static void deliver_sector(void)
{
    unsigned char raw[RAW_SECTOR];
    int submode, audio;

    if (!read_raw(D.pos, raw)) {
        D.reading = 0;
        return;
    }
    D.pos++;
    submode = raw[18];
    audio = (raw[15] == 2) && (submode & 0x04) && (submode & 0x20);
    if ((D.mode & CdlModeRT) && audio) {
        if (!(D.mode & CdlModeSF) || (raw[16] == D.filter.file && raw[17] == D.filter.chan))
            PortXaDecodeSector(raw);
        return;
    }
    if (D.stream && St.active) {
        stream_sector(raw);
        return;
    }
    SDL_LockMutex(D.lock);
    if (D.mode & CdlModeSize1) {
        memcpy(D.sector, raw + 12, 2340);
        D.sector_len = 2340;
    } else {
        memcpy(D.sector, raw + 24, 2048);
        D.sector_len = 2048;
    }
    D.sector_pos = 0;
    SDL_UnlockMutex(D.lock);
    {
        u_char res[8] = {status_byte()};
        fire(sReadyCb, CdlDataReady, res);
    }
}

static void execute(Command *c)
{
    u_char res[8];
    memset(res, 0, sizeof res);
    D.last_com = c->com;
    switch (c->com) {
    case CdlNop:
        break;
    case CdlSetloc:
        D.target = CdPosToInt((CdlLOC *)c->param);
        break;
    case CdlSetmode:
        D.mode = c->param[0];
        break;
    case CdlSetfilter:
        D.filter.file = c->param[0];
        D.filter.chan = c->param[1];
        break;
    case CdlReadN:
    case CdlReadS:
        PortXaFlush();
        D.pos = D.target;
        D.reading = 1;
        D.next_sector_ms = SDL_GetTicks() + 2.0;
        break;
    case CdlPause:
    case CdlStop:
    case CdlStandby:
        D.reading = 0;
        PortXaFlush();
        break;
    case CdlSeekL:
    case CdlSeekP:
        if (c->param[0] | c->param[1] | c->param[2])
            D.target = CdPosToInt((CdlLOC *)c->param);
        D.pos = D.target;
        D.reading = 0;
        break;
    case CdlGetlocP: {
        CdlLOC loc;
        int at = D.pos > 0 ? D.pos - 1 : 0;
        CdIntToPos(at, &loc);
        res[0] = 1;          /* track */
        res[1] = 1;          /* index */
        CdIntToPos(at - 0, (CdlLOC *)&res[2]); /* relative MSF */
        res[5] = loc.minute;
        res[6] = loc.second;
        res[7] = loc.sector;
        goto done;
    }
    case CdlGetTN:
        res[1] = 1;
        res[2] = 1;
        break;
    default:
        break;
    }
    res[0] = status_byte();
done:
    if (c->com == CdlGetlocP)
        ; /* GetlocP answers with no status byte */
    SDL_LockMutex(D.lock);
    memcpy(D.result, res, sizeof res);
    D.complete = 1;
    D.pending--;
    SDL_UnlockMutex(D.lock);
    fire(sSyncCb, CdlComplete, res);
}

static int drive_thread(void *unused)
{
    while (!D.quit) {
        Command c;
        int have = 0;
        Uint32 now = SDL_GetTicks();

        /* the lid closes again with the other disc */
        if (D.lid_open && SDL_TICKS_PASSED(now, D.lid_until)) {
            if (sImage[!sDisc])
                sDisc = !sDisc;
            D.lid_open = 0;
            fprintf(stderr, "lain-pc: disc %d in the drive\n", sDisc + 1);
        }
        SDL_LockMutex(D.lock);
        if (D.qhead != D.qtail) {
            c = D.queue[D.qhead];
            D.qhead = (D.qhead + 1) % 16;
            have = 1;
        }
        SDL_UnlockMutex(D.lock);
        if (have) {
            SDL_Delay(0);
            execute(&c);
            continue;
        }
        if (D.reading && now >= D.next_sector_ms) {
            double period = 1000.0 / ((D.mode & CdlModeSpeed) ? 150.0 : 75.0);
            deliver_sector();
            D.next_sector_ms += period;
            if (D.next_sector_ms < now - 100)
                D.next_sector_ms = now; /* don't race to catch up after a stall */
            continue;
        }
        SDL_Delay(1);
    }
    return 0;
}

static void issue(u_char com, u_char *param, int blocking)
{
    Command c;
    memset(&c, 0, sizeof c);
    c.com = com;
    if (param)
        memcpy(c.param, param, com == CdlSetfilter ? 2 : com == CdlSetmode ? 1 : 4);
    c.blocking = blocking;

    /* the disc-change screen: the player "opens the lid and swaps the disc" */
    if (com == CdlNop && !D.reading && !D.lid_open) {
        Uint32 now = SDL_GetTicks();
        if (D.last_nop == 0 || now - D.last_nop > 3000) {
            if (sImage[0] && sImage[1]) {
                D.lid_open = 1;
                D.lid_until = now + 1200;
            }
        }
        D.last_nop = now;
    }

    SDL_LockMutex(D.lock);
    D.complete = 0;
    D.pending++;
    D.queue[D.qtail] = c;
    D.qtail = (D.qtail + 1) % 16;
    SDL_UnlockMutex(D.lock);
}

static void wait_complete(void)
{
    while (!D.complete)
        SDL_Delay(1);
}

int CdInit(void)
{
    if (!D.thread) {
        D.lock = SDL_CreateMutex();
        D.thread = SDL_CreateThread(drive_thread, "cd", 0);
    }
    D.reading = 0;
    D.mode = 0;
    D.complete = 1;
    return 1;
}

int CdControlF(u_char com, u_char *param)
{
    issue(com, param, 0);
    return 1;
}

int CdControl(u_char com, u_char *param, u_char *result)
{
    issue(com, param, 0);
    wait_complete();
    if (result)
        memcpy(result, D.result, 8);
    return 1;
}

int CdControlB(u_char com, u_char *param, u_char *result)
{
    issue(com, param, 1);
    wait_complete();
    if (result)
        memcpy(result, D.result, 8);
    return 1;
}

int CdSync(int mode, u_char *result)
{
    if (mode == 0)
        wait_complete();
    if (result)
        memcpy(result, D.result, 8);
    return D.complete ? CdlComplete : CdlNoIntr;
}

int CdReady(int mode, u_char *result)
{
    return CdlNoIntr;
}

CdlCB CdSyncCallback(CdlCB func)
{
    CdlCB old = sSyncCb;
    sSyncCb = func;
    return old;
}

CdlCB CdReadyCallback(CdlCB func)
{
    CdlCB old = sReadyCb;
    sReadyCb = func;
    return old;
}

int CdGetSector(void *madr, int size)
{
    int bytes = size * 4;
    SDL_LockMutex(D.lock);
    if (D.sector_pos + bytes > (int)sizeof D.sector)
        bytes = sizeof D.sector - D.sector_pos;
    memcpy(madr, D.sector + D.sector_pos, bytes);
    D.sector_pos += bytes;
    SDL_UnlockMutex(D.lock);
    return 1;
}

int CdLastCom(void)
{
    return D.last_com;
}

int CdRead2(int mode)
{
    u_char m = (u_char)mode;
    D.stream = (mode & CdlModeStream) != 0;
    issue(CdlSetmode, &m, 0);
    issue(CdlReadS, 0, 0);
    return 1;
}

int CdDiskReady(int mode)
{
    return CdlComplete;
}

/* ---- the streaming library ---- */
void StSetRing(u_int *ring_addr, u_int ring_size)
{
    int i;
    for (i = 0; i < ST_SLOTS; i++)
        St.state[i] = 0;
    St.active = 1;
}

void StUnSetRing(void)
{
    St.active = 0;
    D.stream = 0;
}

void StClearRing(void)
{
    int i;
    for (i = 0; i < ST_SLOTS; i++)
        St.state[i] = 0;
}

void StSetStream(u_int mode, u_int start_frame, u_int end_frame, void (*func1)(), void (*func2)())
{
    St.start_frame = start_frame;
    St.end_frame = end_frame;
    StClearRing();
}

u_int StGetNext(u_int **addr, u_int **header)
{
    int i, best = -1;
    SDL_LockMutex(g_intrMutex);
    for (i = 0; i < ST_SLOTS; i++)
        if (St.state[i] == 2 && (best < 0 || St.order[i] < St.order[best]))
            best = i;
    if (best >= 0) {
        St.state[best] = 3;
        *addr = (u_int *)St.mem[best];
        *header = (u_int *)&St.header[best];
    }
    SDL_UnlockMutex(g_intrMutex);
    if (best < 0) {
        /* The movie code polls this up to 4,000,000 times before giving up on a frame; on the
         * console each call took a few microseconds, so it waited seconds for the drive. Spinning
         * here at PC speed would give up in a fraction of that and keep the drive thread from the
         * lock; take the console's time per call instead. */
        Uint64 until = SDL_GetPerformanceCounter() + SDL_GetPerformanceFrequency() / 400000;
        while (SDL_GetPerformanceCounter() < until)
            ;
    }
    return best < 0;
}

u_int StFreeRing(u_int *base)
{
    int i;
    SDL_LockMutex(g_intrMutex);
    for (i = 0; i < ST_SLOTS; i++)
        if ((u_int *)St.mem[i] == base && St.state[i] == 3)
            St.state[i] = 0;
    SDL_UnlockMutex(g_intrMutex);
    return 0;
}

void StCdInterrupt(void)
{
}
