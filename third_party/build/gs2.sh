set -e
. /home/claude/bld/env.sh; cd /home/claude/bld/gs
CF="-Os -ffunction-sections -fdata-sections -D_WIN32_WINNT=0x0A00 -DNDEBUG -w -Wno-implicit-function-declaration -Wno-int-conversion -Wno-incompatible-pointer-types -fno-strict-aliasing -fno-builtin -fno-common -DHAVE_UNISTD_H=1 -DHAVE_SYS_TIME_H=1 -DHAVE_FILE64 -include wobj/pre.h -DHAVE_STDINT_H=1 -DHAVE_INTTYPES_H=1 -DHAVE_SNPRINTF -DGX_COLOR_INDEX_TYPE=\"unsigned long long\" -DWHICH_CMS=\"lcms2mt\" -D__WIN32__ -DWIN32 -I./obj -I./base -I./psi -I./devices"
mkdir -p wobj; O=""
printf "#include <stdio.h>\nFILE *mswin_popen(const char *cmd, const char *mode);\n" > wobj/pre.h
sed -i "s/const char \*path, struct _stat64 \*buf/const char *path, struct stat *buf/; s/ret = _wstat64(uni, buf)/ret = wstat(uni, buf)/" base/gp_mswin.c
for f in gp_mswin gp_winfs gp_wgetv gp_wpapr gp_stdia gp_ntfs gp_win32 gp_wsync; do eval $CC $CF -c base/$f.c  -o wobj/$f.o; O="$O wobj/$f.o"; done
echo compiled
cp bin/gs.a wobj/gsw.a; $AR d wobj/gsw.a gp_unix.o gp_unifs.o gp_unifn.o gp_upapr.o gp_nsync.o gp_stdib.o gp_getnv.o 2>/dev/null || true
eval $CC $CF -D__DLL__ -c psi/gsdll.c -o wobj/gsdll.o
printf "LIBRARY gsdll64\nEXPORTS\n gsapi_revision\n gsapi_new_instance\n gsapi_delete_instance\n gsapi_set_arg_encoding\n gsapi_init_with_args\n gsapi_exit\n gsapi_set_stdio\n" > wobj/gs.def
printf '1 VERSIONINFO\nFILEVERSION 10,8,0,0\nBEGIN\n BLOCK "StringFileInfo" BEGIN BLOCK "040904b0" BEGIN VALUE "FileDescription", "Ghostscript (pdfwrite only)" VALUE "ProductName", "GPL Ghostscript" VALUE "LegalCopyright", "Artifex Software, AGPL-3.0" END END\n BLOCK "VarFileInfo" BEGIN VALUE "Translation", 0x409, 1200 END\nEND\n' > wobj/gs.rc; /opt/llvm-mingw/bin/x86_64-w64-mingw32-windres wobj/gs.rc wobj/gsrc.o
$CXX -shared -static -o wobj/gsdll64.dll $O wobj/gsdll.o wobj/gsrc.o wobj/gs.def -Wl,--start-group wobj/gsw.a -Wl,--end-group -lws2_32 -lgdi32 -luser32 -lshell32 -ladvapi32 -lwinspool -lcomdlg32 -lole32 -Wl,--gc-sections -Wl,--icf=safe -Wl,-s -Wl,--exclude-all-symbols -Wl,-Map,wobj/gs.map
ls -la wobj/gsdll64.dll
