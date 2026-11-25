/* LIBC2's rand and srand (src/lib/c2/rand.s): the PlayStation's generator, 15-bit results.
   The game divides rand() by constants made for RAND_MAX 32767 (track choices, the 1-in-70
   save title, idle media); glibc's 31-bit rand would break them. These replace libc's. */
static unsigned long sNext; /* 0 at boot, as the console's .bss */

int rand(void)
{
    sNext = sNext * 0x41c64e6d + 12345;
    return (sNext >> 16) & 0x7fff;
}

void srand(unsigned int seed)
{
    sNext = seed;
}
