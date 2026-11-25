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

## Status
See the task list in the conversation / commit log.
