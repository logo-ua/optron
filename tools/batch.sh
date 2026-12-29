#!/bin/bash
# batch.sh outsheet.png box cols files... : decode files with the app's decoders and make a contact sheet
A=(); s0=$1; b0=$2; c0=$3; shift 3; for f in "$@"; do A+=("$(realpath "$f")"); done; set -- "$s0" "$b0" "$c0" "${A[@]}"
. /home/claude/bld/env.sh
cd /home/claude/optron/tools; O=$B/optron/app
if [ ! -f ../out/batch.exe ] || [ ../out/batch.exe -ot ../out/Optron.exe ] || [ ../out/batch.exe -ot batch.cpp ]; then $CXX -std=c++20 -O2 -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A000006 -I$P/include -c batch.cpp -o $B/optron/batch.o && $CXX -static -municode -mconsole -o ../out/batch.exe $B/optron/batch.o $O/util.o $O/gfx.o $O/image.o $O/psd.o $O/vec.o $O/textdoc.o $O/files.o $O/agent.o -L$P/lib -lturbojpeg -llcms2 -lz -ld3d11 -ldxgi -lwindowscodecs -ld2d1 -ldwrite -lshlwapi -lole32 -loleaut32 -luuid -ldxguid -lgdi32 -luser32 -lshell32 -ladvapi32 -Wl,--gc-sections -Wl,-s || exit 1; fi
sheet=$1; box=$2; cols=$3; shift 3; rm -rf /tmp/bt; mkdir -p /tmp/bt; for f in "$@"; do echo "Z:$(realpath "$f" | sed 's#/#\\#g')"; done > /tmp/bt/list.txt
timeout ${T:-250} /home/claude/t/w ../out/batch.exe 'Z:\tmp\bt\list.txt' 'Z:\tmp\bt' $box 2>/dev/null | tr -d '\r' | tee /tmp/bt/log.txt
python3 - "$sheet" $box $cols <<'P'
import sys,glob,struct
from PIL import Image, ImageDraw
sheet,box,cols=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]); L=[l.rstrip('\n').split('\t') for l in open('/tmp/bt/log.txt')]
rows=(len(L)+cols-1)//cols; s=Image.new('RGB',(cols*(box+8),max(1,rows)*(box+22)),(60,60,66)); d=ImageDraw.Draw(s)
for k,l in enumerate(L):
    x,y=(k%cols)*(box+8)+4,(k//cols)*(box+22)+2
    try:
        b=open(f'/tmp/bt/{int(l[0]):04d}.raw','rb').read(); w,h=struct.unpack('<ii',b[:8]); im=Image.frombuffer('RGBa',(w,h),b[8:],'raw','BGRa',0,1).convert('RGBA')
        bg=Image.new('RGBA',(w,h),(255,255,255,255)); dd=ImageDraw.Draw(bg)
        for yy in range(0,h,8):
            for xx in range(0,w,8):
                if (xx//8+yy//8)&1: dd.rectangle((xx,yy,xx+7,yy+7),fill=(215,215,220,255))
        bg.alpha_composite(im); s.paste(bg.convert('RGB'),(x+(box-w)//2,y+(box-h)//2))
    except Exception as e: d.text((x+10,y+box//2),'no picture',fill=(255,120,120))
    d.text((x,y+box+4),(l[5] if len(l)>5 else '?')[:int(box/6)],fill=(255,255,255))
s.save(sheet)
P
