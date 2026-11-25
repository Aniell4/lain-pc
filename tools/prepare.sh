#!/bin/sh
# Copy the decomp's source into gen/ and apply the port's fixups (patches/<path>.sed).
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
LAIN=${LAIN:-$ROOT/../lain}
rm -rf "$ROOT/gen"; mkdir -p "$ROOT/gen"
cp -r "$LAIN/src" "$LAIN/include" "$ROOT/gen/"
cd "$ROOT/patches"
find . -name '*.sed' | while read p; do
    t="$ROOT/gen/${p#./}"; t="${t%.sed}"
    sed -i -f "$p" "$t"
done
