# lain-pc

A native PC port of **Serial Experiments Lain** (PlayStation, Pioneer LDC, 1998). It is built from
the matching decompilation at https://github.com/virtualonno/lain, with
[PsyCross](https://github.com/OpenDriver2/PsyCross) (MIT) as the base of the PlayStation layer.

**Bring your own disc.** No game data is in this repository. `tools/extract_assets.py` pulls the
models and images built into the executable out of your own `SLPS_016.03`. Everything else is read
at run time from your own disc images.

## Status

The game is playable on Site A, tested start to grid and through the media player:
- start screen, name entry and the grid, with Lain, the node cells and the level bands
- node-opening clips
- audio nodes with their pictures and word links
- movies in the media player, and the idle movies
- saving and loading. The memory card is a standard 128 KB `.mcr` image, so saves can move to and
  from emulators.
- the disc swap: when the game asks for the other disc, the drive changes images by itself

Not yet tested: Site B itself and the end roll, both of which need disc 2's data.

The original renders at 320x240; the window scales it up (4:3).

## Building (Linux)

You need the 32-bit build dependencies:

```
# Debian/Ubuntu
sudo dpkg --add-architecture i386 && sudo apt update
sudo apt install gcc-multilib g++-multilib libsdl2-dev:i386 libopenal-dev:i386 libgl-dev:i386 pkg-config python3
# Arch (enable [multilib] first)
sudo pacman -S --needed gcc lib32-gcc-libs lib32-sdl2 lib32-openal lib32-mesa pkgconf python
```

Then build it, with your own `SLPS_016.03`:

```
git clone https://github.com/virtualonno/lain ../lain
python3 -I tools/extract_assets.py /path/to/SLPS_016.03 assets_out
sh build.sh
```

The extractor checks each array against the retail executable's checksums.

## Running

```
./build/lain /path/to/Disc1.img /path/to/Disc2.img
```

The images must be raw MODE2/2352: the `.bin`/`.img` of a `.cue`, not `.iso` or `.chd`. Disc 2
is optional until the story reaches Site B; when both images are given, the drive swaps them by
itself.

| Key | PlayStation |
| --- | --- |
| Arrow keys | D-pad |
| V | Circle (confirm) |
| C | Cross |
| Z | Triangle |
| X | Square |
| Enter | Start |
| Space | Select |
| Left Shift / Right Shift | L1 / R1 |
| Left Ctrl / Right Ctrl | L2 / R2 |

In the media player, V on **Play** starts the track, and the caption then reads **Exit**: press V
again to leave. Choosing one of the three keywords instead jumps the grid cursor to another node
that shares that word, as on the console.

Saves go to `~/.local/share/lain-pc/card1.mcr` (or `$XDG_DATA_HOME/lain-pc/`). The game writes one
file on it, `BISLPS-01603LAINdata`, so you can copy the card to an emulator, or point the port at an
emulator's card, and the save carries over.

Environment variables:
- `LAIN_MEMCARD`: path of the memory card image to use instead.
- `LAIN_SPEED`: scales the emulated cost of each frame. The default is 1.0; lower is faster.
- `LAIN_TIMING=1`: prints the frames' emulated costs every two seconds. Useful in bug reports.

## How it works

- **The game itself** is the decomp's C, compiled unchanged apart from a few sed fixups in
  `patches/`, which `tools/prepare.sh` applies to a copy in `gen/`. Sony's libgs and libsnd come
  from the decomp's source too; their hand-written assembly is rewritten in C in `src/lib/`
  (including the table-driven `GsTMDfast*` polygon routines).
- **32-bit, linked below 16 MB.** PlayStation ordering-table packets keep 24-bit pointers, so the
  whole program, `.bss` included, sits below 0x1000000 (`-m32 -no-pie -Ttext-segment=0x400000`).
- **GPU**: a software PlayStation GPU (`src/runtime/port_gpu.c`). It has a 1024x512 VRAM, walks the
  ordering table, and draws GP0 commands with 4/8/15-bit CLUT textures, the four blend modes, the
  mask bit and the top-left fill rule. It shows the display area in 15 or 24 bits at each vblank,
  so movies decoded straight into VRAM appear as they did on the console.
- **GTE**: emulated register by register through PsyCross.
- **MDEC** (`port_mdec.c`): a software MDEC with libpress's tables, fed by a C NITR-BS decoder
  (Lain's own bitstream format).
- **CD-ROM** (`port_cd.c`): an emulated drive thread reading your images at 75/150 sectors a
  second. It handles sync and ready callbacks, ISO9660 lookups, the `St*` streaming ring, XA ADPCM
  with the channel filter (`port_xa.c`), and the lid swap between discs.
- **Timing** (`port_timing.c`): Lain has no clock; a frame lasts as many vblanks as its work took on
  a PlayStation. The port charges each costly operation what it cost on the console (polygons,
  pixels, MDEC macroblocks, bitstream codes) and VSync waits that many fields. A movie's MDEC and
  bitstream unpack overlap, as on the console, so movies lock to the 15 fps stream.
- **Memory card** (`port_mcrd.c`): libmcrd over a raw `.mcr` image, created formatted on first use
  and written back atomically on each change.
- **Sound**: libsnd's sequencer runs on an emulated root counter 2 (240 Hz) over PsyCross's SPU.

### Things the original relies on

These tripped the port and are worth knowing for anyone working on the decomp:
- The start screen's line trails (up to 16 x 127 lines a frame) overrun the 2 x 36000-byte
  `gPacketArea` by up to ~14 KB. In the original link the overrun lands in `gPointDeltas` and an
  OT that is already drawn, so nothing breaks. In any other layout it corrupts what follows; here
  the packet area keeps 32 KB of slack (`src/runtime/port_layout.c`).
- `MulMatrix`/`MulMatrix2` write only the 3x3 rotation; the translation must survive.
  `GsMulCoord3` depends on it for every parented coordinate system: the grid's node cells vanished
  without it.
- The movie code polls `StGetNext` up to four million times before it gives up on a frame. On the
  console that took seconds, so a port has to spend comparable time per poll.
- `rand` is LIBC2's: a `0x41c64e6d`/`12345` LCG returning bits 16-30.
- `LoadMenuTileImage` passes a block from the game's own heap to libc `free`. A host libc aborts
  on that, so the port leaks the block instead (`patches/src/system_menu.c.sed`).

## Licence

Original game: Serial Experiments Lain © 1998 Pioneer LDC. No original game files are in this
repository, and none should ever be added.

This port is derived from the decompilation, so, as its licence requires, it is distributed under
the same terms: the Viral Public License ([LICENSE-VPL](LICENSE-VPL)) and the Source Seppuku
License ([LICENSE-SSL](LICENSE-SSL)). Those terms cover only what is authored here. The original
game and Sony's PlayStation SDK remain their owners'. PsyCross, in `third_party/PsyCross`, keeps
its own MIT licence.
