. /home/claude/bld/env.sh
cd $B/shaderc && cmake -DENABLE_OPT=OFF . > cfg2.log 2>&1; ninja install > bld2.log 2>&1 || tail -20 bld2.log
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
echo "shaderc $(date +%T)"
cd $B/heif && cmake -DCMAKE_DISABLE_FIND_PACKAGE_Brotli=ON -DCMAKE_DISABLE_FIND_PACKAGE_BROTLI=ON -DHAVE_BROTLI=0 -DCMAKE_CXX_FLAGS_RELEASE="-Os -DNDEBUG" . > cfg2.log 2>&1; grep -i brotli cfg2.log CMakeCache.txt | head -5; ninja install > bld2.log 2>&1 || tail -20 bld2.log; echo "heif $(date +%T)"
sed -i 's/ --disable-shared --enable-static/ --disable-avx512 --disable-avx512icl --disable-shared --enable-static/' $B/ffconf.sh; bash $B/ffconf.sh > $B/ffconf.log 2>&1; cd $B/ffmpeg && make -j2 > make.log 2>&1 && make install > inst.log 2>&1; echo "ffmpeg $(date +%T)"
