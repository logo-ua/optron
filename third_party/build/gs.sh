. /home/claude/bld/env.sh
rm -rf $B/gs; cp -r $SRC/gpdl $B/gs; cd $B/gs
for f in config.guess config.sub; do cp $(find /usr/share /home/claude/src -name $f 2>/dev/null | head -1) .; done; [ -e install-sh ] || cp $(find /usr/share /home/claude/src -name install-sh | head -1) .
unset PKG_CONFIG PKG_CONFIG_LIBDIR
export PKG_CONFIG=/bin/false
./configure --host=x86_64-w64-mingw32 --build=x86_64-linux-gnu CC=$CC CXX=$CXX CCAUX=gcc AR=$AR RANLIB=$RANLIB STRIP=$STRIP NM=$NM \
 CFLAGS="-Os -ffunction-sections -fdata-sections -D_WIN32_WINNT=0x0A00 -Wno-error -Wno-implicit-function-declaration -Wno-int-conversion -Wno-incompatible-pointer-types" CFLAGSAUX="-O1 -w" \
 --without-tesseract --disable-cups --disable-dbus --disable-gtk --without-x --without-libidn --without-libpaper --disable-fontconfig --without-ijs --without-pcl --without-xps --without-gpdl --without-pdf --disable-contrib --without-urf --without-libtiff --with-libiconv=no --with-drivers=pdfwrite --disable-dynamic
