# lain-pc (work in progress)

A native PC port of Serial Experiments Lain (PlayStation, 1998), built from the matching
decompilation at https://github.com/virtualonno/lain and PsyCross (MIT) as the PlayStation layer.

Bring your own disc: no game data is in this tree. `tools/extract_assets.py` pulls the models and
images built into the executable from your own `SLPS_016.03`; the rest is read from your disc images.

## Approach
- 32-bit build linked below 16 MB, so PlayStation ordering-table packets keep 24-bit pointers.
- PsyCross in its classic (non-extended) packet layout for libgpu, libgte, libcd, libspu, libpad...
- Sony's libgs and libsnd compiled from the decomp's source; their assembly rewritten in C
  (`src/lib/`).
- Small fixups to the decomp's source live in `patches/` and are applied to a copy (`tools/prepare.sh`).

## Building (Linux)

Dependencies, 32-bit:

```
# Debian/Ubuntu
sudo dpkg --add-architecture i386 && sudo apt update
sudo apt install gcc-multilib g++-multilib libsdl2-dev:i386 libopenal-dev:i386 libgl-dev:i386 pkg-config python3
# Arch (enable [multilib] first)
sudo pacman -S --needed gcc lib32-gcc-libs lib32-sdl2 lib32-openal lib32-mesa pkgconf python
```

Then, with your own `SLPS_016.03` and disc images:

```
git clone https://github.com/virtualonno/lain ../lain
python3 -I tools/extract_assets.py /path/to/SLPS_016.03 assets_out
sh build.sh
./build/lain /path/to/Disc1.img /path/to/Disc2.img
```

The images must be raw MODE2/2352 (the `.bin`/`.img` of a .cue), not .iso or .chd. The disc swap
between Site A and Site B is automatic when both images are given.

## Status
Links and boots to its first disc read; not yet tested with real data. See the commit log.
