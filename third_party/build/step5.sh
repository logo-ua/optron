set -e
. /home/claude/bld/env.sh
mkdir -p $B/uchardet; cd $B/uchardet; cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=$B/tc.cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS_RELEASE="-O2 -DNDEBUG" -DCMAKE_INSTALL_PREFIX=$P -DBUILD_SHARED_LIBS=OFF -DBUILD_BINARY=OFF -DBUILD_STATIC=ON -DCMAKE_POLICY_VERSION_MINIMUM=3.5 $SRC/uchardet > cfg.log 2>&1 && ninja install > bld.log 2>&1; echo "== uchardet"
cat > $P/lib/pkgconfig/spirv-cross-c-shared.pc <<X
prefix=$P
libdir=\${prefix}/lib
includedir=\${prefix}/include/spirv_cross
Name: spirv-cross-c-shared
Description: static SPIRV-Cross C API
Version: 0.67.0
Libs: -L\${libdir} -lspirv-cross-c -lspirv-cross-hlsl -lspirv-cross-glsl -lspirv-cross-core -lc++
Cflags: -I\${includedir}
X
cat > $P/lib/pkgconfig/shaderc.pc <<X
prefix=$P
libdir=\${prefix}/lib
includedir=\${prefix}/include
Name: shaderc
Description: static shaderc
Version: 2026.4
Libs: -L\${libdir} -lshaderc_combined -lc++
Cflags: -I\${includedir}
X
