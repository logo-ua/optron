export TC=/opt/llvm-mingw
export PATH=$TC/bin:$PATH
export HOSTT=x86_64-w64-mingw32
export P=/home/claude/w64
export SRC=/home/claude/src
export B=/home/claude/bld
export CC=$HOSTT-clang CXX=$HOSTT-clang++ AR=$HOSTT-ar RANLIB=$HOSTT-ranlib STRIP=$HOSTT-strip WINDRES=$HOSTT-windres NM=$HOSTT-nm
export OPT="-O2 -ffunction-sections -fdata-sections -fno-math-errno -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A000006"
export PKG_CONFIG_LIBDIR=$P/lib/pkgconfig PKG_CONFIG_PATH= PKG_CONFIG_SYSROOT_DIR=
export PKG_CONFIG="pkg-config --static"
