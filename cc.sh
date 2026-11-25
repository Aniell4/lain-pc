#!/bin/sh
# compile one unit for the PC port
R=/home/claude/port; P=$R/third_party/PsyCross
exec gcc -m32 -std=gnu11 -include $R/include/port_compat.h -c -w -g -O1 -fno-strict-aliasing -fcommon -fno-pie -I$R/include -I$R/gen/include -I$P/include/psx -I$P/include -I${ASSETS:-/home/claude/gamedata/assets} -I$R/gen/src/lib/snd -I$R/gen/src/lib/snd/vm "$@"
