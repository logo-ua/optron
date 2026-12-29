. /home/claude/bld/env.sh
mkdir -p $B/ffmpeg && cd $B/ffmpeg
$SRC/ffmpeg/configure --prefix=$P --enable-cross-compile --target-os=mingw32 --arch=x86_64 --cross-prefix=x86_64-w64-mingw32- \
 --cc=x86_64-w64-mingw32-clang --cxx=x86_64-w64-mingw32-clang++ --pkg-config=pkg-config --pkg-config-flags=--static \
 --extra-cflags="-I$P/include -ffunction-sections -fdata-sections -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A000006" --extra-ldflags="-L$P/lib" --optflags="-O2" \
 --disable-avx512 --disable-avx512icl --disable-shared --enable-static --disable-programs --disable-doc --disable-debug --disable-avdevice \
 --disable-autodetect --enable-d3d11va --enable-schannel --enable-zlib --enable-iconv --enable-libdav1d --enable-libjxl \
 --disable-encoders --enable-encoder=png,mjpeg --disable-muxers --disable-filters --disable-indevs --disable-outdevs \
 --enable-filter=scale,format,aformat,null,anull,bwdif,yadif,hflip,vflip,transpose,rotate,crop,pad,fps,setpts,asetpts,split,asplit,overlay,concat,trim,atrim,aresample,volume,pan,atempo,equalizer,lowshelf,highshelf,alimiter,acompressor,dynaudnorm,loudnorm,amix,amerge,channelsplit,color,anullsrc,gainmap,fieldmatch,decimate,pullup,setparams,setsar,setdar,colorspace,sidedata,hstack,vstack,xstack
