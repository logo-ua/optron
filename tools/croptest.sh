#!/bin/bash
# builds the test tool for cutting frames out of files
. /home/claude/bld/env.sh; cd /home/claude/optron/tools; O=$B/optron/app
$CXX -std=c++20 -O2 -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A000006 -I$P/include -c croptest.cpp -o $B/optron/croptest.o && $CXX -static -municode -mconsole -o ../out/croptest.exe $B/optron/croptest.o $O/util.o $O/gfx.o $O/image.o $O/crop.o $O/psd.o $O/files.o $O/agent.o -L$P/lib -lturbojpeg -llcms2 -lz -ld3d11 -ldxgi -lwindowscodecs -ld2d1 -ldwrite -lshlwapi -lole32 -loleaut32 -luuid -ldxguid -lgdi32 -luser32 -lshell32 -ladvapi32 -Wl,--gc-sections -Wl,-s
