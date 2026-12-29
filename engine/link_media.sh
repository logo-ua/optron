#!/bin/bash
set -e
. /home/claude/bld/env.sh
cd /home/claude/optron/engine
$WINDRES media.rc -o $B/optron/media_rc.o
$CXX -std=c++20 $OPT -DLIBRAW_NODLL -DLIBHEIF_STATIC_BUILD -I$P/include -c image.cpp -o $B/optron/e_image.o
$CXX -std=c++20 $OPT -I$P/include -c tags.cpp -o $B/optron/e_tags.o
$CC $OPT -c stubs.c -o $B/optron/e_stubs.o
LIBS=$(PKG_CONFIG_LIBDIR=$P/lib/pkgconfig pkg-config --static --libs mpv | sed 's/-lm //g')
$CXX -shared -static -o /home/claude/optron/out/optron-media.dll $B/optron/e_image.o $B/optron/e_stubs.o $B/optron/e_tags.o $B/optron/media_rc.o media.def -L$P/lib -Wl,--start-group -lheif -lraw -ltiff -lzstd -ljpeg $LIBS -llcms2 -lavformat -lavcodec -lavfilter -lswscale -lswresample -lavutil -ldav1d -lfreetype -lharfbuzz -lfribidi -Wl,--end-group \
  -ld3d11 -ldxgi -ldxguid -lws2_32 -lbcrypt -lsecur32 -lncrypt -lcrypt32 -lole32 -loleaut32 -lshlwapi -lgdi32 -luser32 -lusp10 -ldwrite -lwinmm -lksuser -lavrt -lpropsys -luuid -lshell32 -ladvapi32 -lruntimeobject \
  -Wl,--gc-sections -Wl,--icf=safe -Wl,-s -Wl,--exclude-all-symbols -Wl,--out-implib,$B/optron/liboptron-media.dll.a "$@"
ls -la /home/claude/optron/out/optron-media.dll
