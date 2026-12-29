set -e
. /home/claude/bld/env.sh
cmk(){ n=$1; shift; s=$1; shift; mkdir -p $B/$n; cd $B/$n; cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=$B/tc.cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS_RELEASE="-O2 -DNDEBUG" -DCMAKE_CXX_FLAGS_RELEASE="-O2 -DNDEBUG" -DCMAKE_INSTALL_PREFIX=$P -DBUILD_SHARED_LIBS=OFF -DCMAKE_POLICY_VERSION_MINIMUM=3.5 "$@" $s > cfg.log 2>&1 || { tail -30 cfg.log; exit 1; }; ninja install > bld.log 2>&1 || { tail -40 bld.log; exit 1; }; echo "== $n ok"; }
# win-iconv
cd $SRC/win-iconv; $CC $OPT -c win_iconv.c -o $B/win_iconv.o -DUSE_LIBICONV_DLL=0 2>/dev/null || $CC $OPT -c win_iconv.c -o $B/win_iconv.o; $AR rcs $P/lib/libiconv.a $B/win_iconv.o; cp iconv.h $P/include/; echo "== iconv ok"
cmk shaderc $SRC/shaderc -DSHADERC_SKIP_TESTS=ON -DSHADERC_SKIP_EXAMPLES=ON -DSHADERC_SKIP_COPYRIGHT_CHECK=ON -DSPIRV_SKIP_EXECUTABLES=ON -DENABLE_GLSLANG_BINARIES=OFF -DSPIRV_SKIP_TESTS=ON -DENABLE_HLSL=OFF -DSHADERC_ENABLE_WERROR_COMPILE=OFF -DSPIRV_WERROR=OFF
cmk spirvcross $SRC/spirv-cross -DSPIRV_CROSS_CLI=OFF -DSPIRV_CROSS_ENABLE_TESTS=OFF -DSPIRV_CROSS_SHARED=OFF -DSPIRV_CROSS_STATIC=ON -DSPIRV_CROSS_ENABLE_MSL=OFF -DSPIRV_CROSS_ENABLE_CPP=OFF -DSPIRV_CROSS_ENABLE_REFLECT=OFF -DSPIRV_CROSS_ENABLE_C_API=ON -DSPIRV_CROSS_EXCEPTIONS_TO_ASSERTIONS=OFF
