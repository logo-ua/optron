#!/bin/sh
# Builds OPTRON.exe (the interface): ./build.sh [test]. The engines are built by engine/link_*.sh and are taken from out/ ready made.
# Where the compiler and the libraries are: third_party/build/ubuntu.sh, if ui.sh beside it has prepared them, else env.sh. OPTRON_ENV names another file.
set -e
cd "$(dirname "$0")"
ENV=third_party/build/env.sh; [ -d third_party/ready ] && ENV=third_party/build/ubuntu.sh
. "$(readlink -f "${OPTRON_ENV:-$ENV}")"
KIND=${1:-app}; O=${OPTRON_OBJ:-$B/obj}/$KIND; mkdir -p "$O" out
F="-std=c++20 -O2 -femulated-tls -ffunction-sections -fdata-sections -fno-rtti -Wall -Wno-unused-variable -Wno-misleading-indentation -Wno-unknown-pragmas -Wno-switch -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A000006 -DWINVER=0x0A00 -I$P/include -I$P/include/pdfium -I$P/include/winrt"
OUT=out/Optron.exe; [ "$KIND" = test ] && { F="$F -DOPTRON_TEST"; mkdir -p outT; OUT=outT/Optron.exe; for d in out/*.dll; do cmp -s "$d" "outT/$(basename "$d")" || cp -f "$d" outT/; done; }
F="$F -DPLATE_GUEST -Wno-unused-function"
NEW=""; for f in src/*.cpp src/dash/*.cpp; do n=$(basename "$f" .cpp); [ -f "$O/$n.o" ] && [ "$O/$n.o" -nt "$f" ] && [ -z "$(find src -name '*.h' -newer "$O/$n.o")" ] || NEW="$NEW $f"; done
echo $NEW | tr ' ' '\n' | grep . | xargs -r -P "$(nproc)" -I{} sh -c 'echo "cc {}"; '"$CXX $F"' -c {} -o '"$O"'/$(basename {} .cpp).o'
(cd res && $WINDRES -c 65001 optron.rc -o "$O/res.o")
# loaded on first use: the helper that waits for Space in Explorer needs none of them
L=""; for d in d3d11 d2d1 DWrite dwmapi SHLWAPI SHCORE ole32 OLEAUT32 SHELL32 comdlg32; do L="$L -Wl,--delayload=$d.dll"; done
$CXX -fuse-ld=lld -static -municode -mwindows -o "$OUT" "$O"/*.o -L"$P/lib" -lturbojpeg -llcms2 -lz -ld3d11 -ldxgi -ld2d1 -ldwrite -lwindowscodecs -ldwmapi -lshlwapi -lshcore -lole32 -loleaut32 -luuid -ldxguid -lgdi32 -luser32 -lshell32 -ladvapi32 -lcomdlg32 $L -ldelayimp -Wl,--gc-sections -Wl,--icf=safe -Wl,-s -lwinpthread
ls -l "$OUT"
