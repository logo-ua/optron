set -e
. /home/claude/bld/env.sh
cmk(){ n=$1; shift; s=$1; shift; mkdir -p $B/$n; cd $B/$n; cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=$B/tc.cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS_RELEASE="-O2 -DNDEBUG" -DCMAKE_CXX_FLAGS_RELEASE="-O2 -DNDEBUG" -DCMAKE_INSTALL_PREFIX=$P -DBUILD_SHARED_LIBS=OFF -DCMAKE_POLICY_VERSION_MINIMUM=3.5 "$@" $s > cfg.log 2>&1 || { tail -30 cfg.log; exit 1; }; ninja install > bld.log 2>&1 || { tail -40 bld.log; exit 1; }; echo "== $n ok"; }
msn(){ n=$1; shift; s=$1; shift; rm -rf $B/$n; meson setup $B/$n $s --cross-file $B/cross.ini --prefix $P --libdir lib --buildtype release -Doptimization=2 -Db_ndebug=true --default-library static --wrap-mode nofallback "$@" > $B/$n.cfg.log 2>&1 || { tail -40 $B/$n.cfg.log; exit 1; }; ninja -C $B/$n install > $B/$n.bld.log 2>&1 || { tail -40 $B/$n.bld.log; exit 1; }; echo "== $n ok"; }
cmk zlib $SRC/zlib -DZLIB_BUILD_SHARED=OFF -DZLIB_BUILD_TESTING=OFF -DZLIB_BUILD_EXAMPLES=OFF
ls $P/lib
cmk jpeg $SRC/libjpeg-turbo -DENABLE_SHARED=OFF -DWITH_TOOLS=OFF -DWITH_TESTS=OFF -DWITH_FUZZ=OFF
msn lcms2 $SRC/lcms2 -Dutils=false -Dtests=disabled
msn dav1d $SRC/dav1d -Denable_tools=false -Denable_tests=false -Denable_examples=false
msn freetype $SRC/freetype -Dbrotli=disabled -Dbzip2=disabled -Dharfbuzz=disabled -Dpng=disabled -Dtests=disabled -Dzlib=system
msn fribidi $SRC/fribidi -Ddocs=false -Dtests=false -Dbin=false
msn harfbuzz $SRC/harfbuzz -Dtests=disabled -Ddocs=disabled -Dutilities=disabled -Dfreetype=enabled -Dglib=disabled -Dgobject=disabled -Dcairo=disabled -Dicu=disabled -Dintrospection=disabled -Dbenchmark=disabled
msn libass $SRC/libass -Dfontconfig=disabled -Ddirectwrite=enabled -Dasm=enabled -Dlibunibreak=disabled -Dtest=disabled
