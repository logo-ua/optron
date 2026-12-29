#!/bin/bash
# test build of Optron.exe: the Explorer selection comes from a file, dropped files from another, deleting skips the recycle bin
. /home/claude/bld/env.sh; cd /home/claude/optron/src; O=$B/optron/app; T=/tmp/optronT; mkdir -p $T
for f in agent app_core files; do $CXX -std=c++20 -O2 -DOPTRON_TEST -fno-rtti -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A000006 -I$P/include -c $f.cpp -o $T/$f.o || exit 1; done
for d in d3d11 d2d1 DWrite dwmapi SHLWAPI SHCORE ole32 OLEAUT32 SHELL32 comdlg32; do L="$L -Wl,--delayload=$d.dll"; done
$CXX -static -municode -mwindows -o ../outT/Optron.exe $(ls $O/*.o | grep -vE '/(agent|app_core|files).o') $T/agent.o $T/app_core.o $T/files.o -L$P/lib -lturbojpeg -llcms2 -lz -ld3d11 -ldxgi -ld2d1 -ldwrite -lwindowscodecs -ldwmapi -lshlwapi -lshcore -lole32 -loleaut32 -luuid -ldxguid -lgdi32 -luser32 -lshell32 -ladvapi32 -lcomdlg32 $L -ldelayimp -Wl,--gc-sections -Wl,-s
for f in optron-media optron-vector pdfium gsdll64; do cmp -s ../out/$f.dll ../outT/$f.dll || cp -f ../out/$f.dll ../outT/$f.dll; done
