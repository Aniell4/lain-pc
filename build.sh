#!/bin/sh
# Build lain-pc.
#   LAIN=/path/to/virtualonno/lain  ASSETS=/path/to/extracted/assets  sh build.sh
# ASSETS is what tools/extract_assets.py wrote from your own SLPS_016.03.
# Needs: gcc/g++ with 32-bit multilib, 32-bit SDL2, OpenAL and GL development files, python3.
set -e
ROOT=$(cd "$(dirname "$0")" && pwd)
LAIN=${LAIN:-$ROOT/../lain}
ASSETS=${ASSETS:-$ROOT/assets_out}
JOBS=${JOBS:-$(nproc 2>/dev/null || echo 4)}
B=$ROOT/build
P=$ROOT/third_party/PsyCross
export LAIN ASSETS

[ -d "$LAIN/src" ] || { echo "LAIN must point at a checkout of virtualonno/lain" >&2; exit 1; }
[ -d "$ASSETS/content" ] || { echo "run: python3 -I tools/extract_assets.py SLPS_016.03 $ASSETS" >&2; exit 1; }

sh "$ROOT/tools/prepare.sh"
rm -rf "$B/game" "$B/lib" "$B/psycross" "$B/libpsycross.a"   # never link stale objects
mkdir -p "$B/game" "$B/lib" "$B/psycross"

CFLAGS="-m32 -std=gnu11 -O1 -g -w -fno-strict-aliasing -fcommon -fno-pie \
 -include $ROOT/include/port_compat.h -I$ROOT/include -I$ROOT/gen/include -I$P/include/psx -I$P/include \
 -I$ASSETS -I$ROOT/gen/src/lib/snd -I$ROOT/gen/src/lib/snd/vm $(pkg-config --cflags sdl2 2>/dev/null || echo -I/usr/include/SDL2)"
PFLAGS="-m32 -O1 -g -w -fno-pie -DUSE_EXTENDED_PRIM_POINTERS=0 -DUSE_PGXP=0 -I$P/include -I$P/include/psx \
 $(pkg-config --cflags sdl2 2>/dev/null || echo -I/usr/include/SDL2) -I/usr/include/AL"

cc_one() { # src obj
    gcc $CFLAGS -c "$1" -o "$2" || { echo "FAILED: $1" >&2; return 1; }
}

# The decomp's libgte modules PsyCross already provides, and those needing types it lacks
# (the subdividing TMD routines, which the game never reaches: see src/lib/tmd_fast.c).
skip_gte() {
    case "$(basename "$1")" in
        [Dd][Vv]*|ratan.c|reg03.c) return 0 ;;
    esac
    return 1
}

echo "== PsyCross"
for f in $(find "$P/src" \( -name '*.C' -o -name '*.c' \) ! -name LIBCD.C ! -name LIBGPU.C ! -name LIBMCRD.C ! -name glad.c); do
    gcc -x c -std=gnu11 -include "$ROOT/include/port_compat.h" $PFLAGS -c "$f" -o "$B/psycross/$(basename "$f").o"
done
for f in $(find "$P/src" -name '*.cpp' ! -name PsyX_GPU.cpp ! -name PsyX_render.cpp); do
    g++ -std=gnu++17 $PFLAGS -c "$f" -o "$B/psycross/$(basename "$f").o"
done
objcopy -W rsin -W rcos "$B/psycross/LIBGTE.C.o"
objcopy -W SetRCnt -W ResetRCnt "$B/psycross/LIBAPI.C.o"   # src/runtime/port_misc.c   # Sony's own, from the decomp, win
# PsyCross's unimplemented SPU calls; src/runtime/port_xa.c implements them
objcopy -W SpuSetCommonAttr -W SpuSetCommonCDVolume -W SpuSetCommonCDMix -W SpuSetIRQ \
    -W SpuSetIRQAddr -W SpuSetIRQCallback -W SpuReadDecodedData "$B/psycross/LIBSPU.C.o"
rm -f "$B/libpsycross.a"; ar rcs "$B/libpsycross.a" "$B"/psycross/*.o

echo "== game"
for f in "$ROOT"/gen/src/*.c "$ROOT"/src/*.c "$ASSETS"/data/*.c; do
    cc_one "$f" "$B/game/$(basename "$f" .c).o"
done

echo "== libraries"
for d in libgs snd snd/vm gte; do
    for f in "$ROOT"/gen/src/lib/$d/*.c; do
        [ "$d" = gte ] && skip_gte "$f" && continue
        cc_one "$f" "$B/lib/$(echo $d | tr / _)_$(basename "$f" .c).o"
    done
done
cc_one "$ROOT/gen/src/lib/press/encspu.c" "$B/lib/press_encspu.o"
cc_one "$ROOT/gen/src/lib/nitrbs/INIT.c" "$B/lib/nitrbs_INIT.o"
for f in "$ROOT"/src/lib/*.c "$ROOT"/src/runtime/*.c; do
    cc_one "$f" "$B/lib/port_$(basename "$f" .c).o"
done
for f in "$ROOT"/src/runtime/*.cpp; do
    g++ -m32 -O1 -g -w -fno-pie -c "$f" -o "$B/lib/port_$(basename "$f" .cpp).o"
done

echo "== link"
g++ -m32 -no-pie -Wl,-Ttext-segment=0x400000 -Wl,--wrap=AllocHeapBlock -o "$B/lain" "$B"/game/*.o "$B"/lib/*.o "$B/libpsycross.a" \
    $(pkg-config --libs sdl2 2>/dev/null || echo -lSDL2) -lopenal -lm
echo "built $B/lain"
