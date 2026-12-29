#!/bin/sh
# Packs OPTRON-Setup.exe out of what has been built, and OPTRON-Setup.zip with it inside. NSIS 3.09 or later is needed.
set -e
cd "$(dirname "$0")"
makensis -V2 -INPUTCHARSET UTF8 -DAPP=optron -DVERSION=2.2.1 -DICON=../res/optron.ico -DLIST=files.nsh -DOUT=../OPTRON-Setup.exe setup.nsi
cd ..
python3 -c "import zipfile; zipfile.ZipFile('OPTRON-Setup.zip', 'w', zipfile.ZIP_DEFLATED).write('OPTRON-Setup.exe')"
ls -l OPTRON-Setup.exe OPTRON-Setup.zip
