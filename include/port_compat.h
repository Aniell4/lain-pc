/* Force-included in every unit of the PC port: names Sony's headers had that PsyCross lacks. */
#ifndef PORT_COMPAT_H
#define PORT_COMPAT_H
#include <assert.h>
#include <stddef.h>

#ifndef ONE
#define ONE 4096
#endif

/* EncSPU (libpress, decompiled in src/lib/press/encspu.c) */
#define ENCSPU_ENCODE_ERROR         (-1)
#define ENCSPU_ENCODE_WHOLE         0
#define ENCSPU_ENCODE_START         (1 << 0)
#define ENCSPU_ENCODE_CONTINUE      (1 << 1)
#define ENCSPU_ENCODE_END           ((1 << 0) | (1 << 1))
#define ENCSPU_ENCODE_LOOP          1
#define ENCSPU_ENCODE_NO_LOOP       0
#define ENCSPU_ENCODE_ENDIAN_LITTLE 0
#define ENCSPU_ENCODE_ENDIAN_BIG    1
typedef struct {
    short *src;
    short *dest;
    short *work;
    long size;
    long loop_start;
    char loop;
    char byte_swap;
    char proceed;
    char quality;
} ENCSPUENV;
long EncSPU(ENCSPUENV *env);
#endif
