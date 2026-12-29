# Ubuntu's clang and lld with the headers and import libraries of mingw-w64, and what ui.sh has prepared. For build.sh, which runs in the root folder
export B=$PWD/third_party/ready
export P=$B/w64
export TGT=x86_64-w64-mingw32
export CC="clang --target=$TGT" CXX="clang++ --target=$TGT" WINDRES=$TGT-windres
