set -e
. /home/claude/bld/env.sh
cd $B/ffmpeg && make -j3 > make.log 2>&1 && make install > inst.log 2>&1
ls -la $P/lib/libav*.a $P/lib/libsw*.a
