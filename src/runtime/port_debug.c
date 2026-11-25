/* Diagnostics for the PC port (linked with -Wl,--wrap=AllocHeapBlock). */
#include <stdio.h>

typedef struct HeapBlock {
    unsigned int tag, size;
    struct HeapBlock *next, *previous;
} HeapBlock;
extern void *gHeapBase;
extern int gHeapSize, gHeapUsed, gHeapPeakUsed;
void *__real_AllocHeapBlock(int size);

void *__wrap_AllocHeapBlock(int size)
{
    void *p = __real_AllocHeapBlock(size);
    if (!p && size) {
        HeapBlock *b = (HeapBlock *)gHeapBase;
        int n = 0;
        fprintf(stderr, "lain-pc: AllocHeapBlock(%d) failed: %d used, peak %d\n", size, gHeapUsed, gHeapPeakUsed);
        for (; b && n < 200; b = b->next, n++)
            fprintf(stderr, "  %p %.4s %u\n", (void *)b, (char *)&b->tag, b->size);
    }
    return p;
}
