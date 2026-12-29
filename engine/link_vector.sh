#!/bin/bash
set -e
. /home/claude/bld/env.sh
cd /home/claude/optron/engine
$WINDRES vector.rc -o $B/optron/vector_rc.o
$CXX -std=c++20 $OPT -DLIBREVENGE_BUILD=1 -DLIBREVENGE_STREAM_BUILD=1 -DLIBCDR_BUILD=1 -I$P/include -c vector.cpp -o $B/optron/e_vector.o
$CXX -shared -static -o /home/claude/optron/out/optron-vector.dll $B/optron/e_vector.o $B/optron/vector_rc.o vector.def -L$P/lib -Wl,--start-group -lcdrx -lresvg -llcms2 -lz -liconv -Wl,--end-group \
  -lws2_32 -lbcrypt -luserenv -lntdll -ladvapi32 -lole32 -lsynchronization -Wl,--gc-sections -Wl,--icf=safe -Wl,-s -Wl,--exclude-all-symbols "$@"
ls -la /home/claude/optron/out/optron-vector.dll
