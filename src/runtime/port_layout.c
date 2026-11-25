/* Memory layout the original program depends on.
 *
 * The start screen's sixteen line trails (up to 16 x 127 GsGLINE packets of 24 bytes, ~48 KB a
 * frame) overrun the second half of gPacketArea (2 x 36000 bytes) by up to ~14 KB. In the original link (config/lain/commons.tsv) the next array is
 * gPointDeltas and then gOtTags0 (the other buffer's OT, already drawn and cleared before reuse), so
 * the overrun was harmless; in the port's own link
 * it landed on the grid's camera path (gWeightedBezierPoints) and sent the camera to INT_MIN.
 * The packet area keeps 32 KB of slack behind it here. */
typedef unsigned char PACKET;

struct {
    PACKET area[2][36000];
    PACKET overrun[32768];
} gPortPacketArea __attribute__((nocommon, aligned(8)));

__asm__(".globl gPacketArea\n.set gPacketArea, gPortPacketArea");
