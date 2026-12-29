#!/bin/sh
# Prepares what the interface of OPTRON is compiled against, on Ubuntu 24.04 and with its own packages only:
#   sudo apt install clang lld llvm cmake ninja-build nasm g++-mingw-w64-x86-64-posix git curl
#   third_party/build/ui.sh        everything goes into third_party/ready; then ./build.sh
# The engines are not built here. PDFium comes ready from its makers, the other three from an installed OPTRON: see README.md.
set -e
cd "$(dirname "$0")/.."
HERE=$PWD/build; READY=$PWD/ready; TO=$READY/w64
mkdir -p "$READY/src" "$TO/include/pdfium" "$TO/include/winrt" "$TO/include/mpv"

fetch() { # the library in the version of versions.txt: name, address, commit, tag
  set -- $(awk -v name="$1" '$1 == name' versions.txt)
  [ -d "$READY/src/$1" ] || git -c advice.detachedHead=false clone --quiet --depth 1 --branch "$4" "$2" "$READY/src/$1"
  [ "$(git -C "$READY/src/$1" rev-parse HEAD)" = "$3" ] || { echo "$1: not the commit of versions.txt"; exit 1; }
}
build() { # name, options for cmake
  name=$1; shift
  cmake -S "$READY/src/$name" -B "$READY/b-$name" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$HERE/ubuntu.cmake" -DCMAKE_INSTALL_PREFIX="$TO" "$@" > "$READY/$name.log"
  cmake --build "$READY/b-$name" >> "$READY/$name.log"
  cmake --install "$READY/b-$name" >> "$READY/$name.log"
}

fetch zlib; build zlib -DZLIB_BUILD_SHARED=OFF -DZLIB_BUILD_TESTING=OFF
[ -e "$TO/lib/libz.a" ] || cp "$TO/lib/libzs.a" "$TO/lib/libz.a"
fetch libjpeg-turbo; build libjpeg-turbo -DENABLE_SHARED=OFF -DWITH_TOOLS=OFF -DWITH_TESTS=OFF
fetch lcms2
(cd "$READY" && mkdir -p b-lcms2 && cd b-lcms2 && clang --target=x86_64-w64-mingw32 -O2 -ffunction-sections -fdata-sections -D_WIN32_WINNT=0x0A00 -I../src/lcms2/include -c ../src/lcms2/src/*.c && x86_64-w64-mingw32-ar crs "$TO/lib/liblcms2.a" ./*.o && cp ../src/lcms2/include/lcms2*.h "$TO/include")
fetch mpv; cp "$READY/src/mpv/include/mpv/"*.h "$TO/include/mpv"

# PDFium: the headers, and the library itself, which the program takes as it is
RELEASE=$(awk '$1 == "pdfium" {print $2}' versions.txt | sed 's#/tag/#/download/#; s#chromium/#chromium%2F#')
[ -e "$READY/pdfium.tgz" ] || curl -fsSL --retry 3 "$RELEASE/pdfium-win-x64.tgz" -o "$READY/pdfium.tgz"
mkdir -p "$READY/pdfium" && tar xzf "$READY/pdfium.tgz" -C "$READY/pdfium"
cp "$READY/pdfium/include/"*.h "$TO/include/pdfium"
mkdir -p ../out && cp "$READY/pdfium/bin/pdfium.dll" ../out

# the player of Windows itself (keys and cards of the media): Ubuntu's mingw-w64 does not describe it yet
MINGW=1ab7bf398d6e72d16186026ec47b37768bfe57eb
if [ ! -d "$READY/src/mingw-w64" ]; then
  git init --quiet "$READY/src/mingw-w64" && cd "$READY/src/mingw-w64"
  git remote add origin https://github.com/mingw-w64/mingw-w64.git
  git config core.sparseCheckout true
  printf '%s\n' '/mingw-w64-headers/include/windows.*.h' '/mingw-w64-headers/include/systemmedia*.h' > .git/info/sparse-checkout
  git fetch --quiet --depth 1 --filter=blob:none origin "$MINGW" && git checkout --quiet FETCH_HEAD
fi
cp "$READY/src/mingw-w64/mingw-w64-headers/include/"windows.*.h "$READY/src/mingw-w64/mingw-w64-headers/include/"systemmedia*.h "$TO/include/winrt"
echo "ready: $TO"
