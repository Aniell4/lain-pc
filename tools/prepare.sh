#!/bin/sh
# Copy the decomp's source into gen/ and apply the port's fixups (patches/<path>.sed).
set -e
LAIN=${LAIN:-/home/claude/src/lain}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
rm -rf "$ROOT/gen"; mkdir -p "$ROOT/gen"
cp -r "$LAIN/src" "$LAIN/include" "$ROOT/gen/"
cd "$ROOT/patches"
find . -name '*.sed' | while read p; do
    t="$ROOT/gen/${p#./}"; t="${t%.sed}"
    sed -i -f "$p" "$t"
done
